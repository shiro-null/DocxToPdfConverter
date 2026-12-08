#include "GeometryInvariantChecker.h"
#include "SvgVisualReportWriter.h"
#include "VisualHarnessScenarios.h"
#include "core/d2p/LayoutEngine.h"
#include "core/d2p/LayoutLogger.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace {

    class StandardErrorRedirectorGuard {
    private:
        std::streambuf* original_stderr_buffer = nullptr;
        std::ofstream log_file_stream;

    public:
        explicit StandardErrorRedirectorGuard(const std::filesystem::path& log_file_path) {
            std::error_code create_error;
            if (log_file_path.has_parent_path()) {
                std::filesystem::create_directories(log_file_path.parent_path(), create_error);
            }
            log_file_stream.open(log_file_path, std::ios::out | std::ios::trunc);
            if (log_file_stream.is_open()) {
                original_stderr_buffer = std::cerr.rdbuf(log_file_stream.rdbuf());
            }
        }

        ~StandardErrorRedirectorGuard() {
            if (original_stderr_buffer != nullptr) {
                std::cerr.rdbuf(original_stderr_buffer);
            }
            if (log_file_stream.is_open()) {
                log_file_stream.flush();
                log_file_stream.close();
            }
        }

        StandardErrorRedirectorGuard(const StandardErrorRedirectorGuard&) = delete;
        StandardErrorRedirectorGuard& operator=(const StandardErrorRedirectorGuard&) = delete;
    };

    std::filesystem::path resolve_visual_reports_directory() {
        const std::filesystem::path current_directory = std::filesystem::current_path();
        const std::vector<std::filesystem::path> candidate_test_data_directories = {
            current_directory / "test_data",
            current_directory / ".." / "test_data",
            current_directory / ".." / ".." / "test_data"
        };

        for (const std::filesystem::path& candidate_dir : candidate_test_data_directories) {
            std::error_code check_error;
            if (std::filesystem::exists(candidate_dir, check_error) &&
                std::filesystem::is_directory(candidate_dir, check_error)) {
                return (candidate_dir / "visual_reports").lexically_normal();
            }
        }

        return (current_directory / "test_data" / "visual_reports").lexically_normal();
    }

    std::optional<std::string> verify_scenario_functional_invariants(
        const VisualHarness::VisualScenarioDefinition& scenario,
        const CoreLogic::DocumentDataOutput& document_output,
        const CoreLogic::DocumentDataOutput* scenario_04_substitute_output
    ) {
        if (scenario.scenario_identifier == "01_typography_and_vietnamese") {
            if (document_output.output_pages.empty()) {
                return "Kich ban 01 khong co trang nao.";
            }
            const CoreLogic::OutputPage& page1 = document_output.output_pages[0];
            std::size_t yellow_highlight_count = 0;
            bool found_merged_underline_text = false;
            for (const CoreLogic::OutputRectangle& rect : page1.rectangle_blocks) {
                if (rect.fill_color == "#FEF08A") {
                    ++yellow_highlight_count;
                }
            }
            for (const CoreLogic::OutputTextBlock& text_block : page1.text_blocks) {
                if (text_block.is_underline && text_block.text_content.find("Gạch chân") != std::string::npos) {
                    found_merged_underline_text = true;
                }
            }
            if (yellow_highlight_count != 1) {
                return "Kich ban 01: Highlight '#FEF08A' khong gop thanh 1 OutputRectangle duy nhat (count=" +
                    std::to_string(yellow_highlight_count) + ").";
            }
            if (!found_merged_underline_text) {
                return "Kich ban 01: Cum 'Gạch chân' khong duoc gop thanh 1 OutputTextBlock lien mach.";
            }
        } else if (scenario.scenario_identifier == "02_tabs_and_pagination_rules") {
            if (document_output.output_pages.size() < 2) {
                return "Kich ban 02 phai co it nhat 2 trang.";
            }
            const CoreLogic::OutputPage& page1 = document_output.output_pages[0];
            const CoreLogic::OutputPage& page2 = document_output.output_pages[1];

            bool has_blue_shading_on_page1 = false;
            for (const CoreLogic::OutputRectangle& rect : page1.rectangle_blocks) {
                if (rect.fill_color == "#EFF6FF") {
                    has_blue_shading_on_page1 = true;
                }
            }
            bool has_blue_shading_on_page2 = false;
            for (const CoreLogic::OutputRectangle& rect : page2.rectangle_blocks) {
                if (rect.fill_color == "#EFF6FF") {
                    has_blue_shading_on_page2 = true;
                }
            }
            if (!has_blue_shading_on_page1 || !has_blue_shading_on_page2) {
                return "Kich ban 02: Doan shading '#EFF6FF' phai cat doi qua ranh gioi trang 1 va trang 2.";
            }

            bool wrapped_right_tab_starts_at_left_margin = false;
            for (const CoreLogic::OutputTextBlock& text_block : page1.text_blocks) {
                if (text_block.text_content.rfind("Cụm bên phải", 0) == 0 &&
                    std::fabs(text_block.coordinate_x - 60.0f) <= 1.0f) {
                    wrapped_right_tab_starts_at_left_margin = true;
                }
            }
            if (!wrapped_right_tab_starts_at_left_margin) {
                return "Kich ban 02: Dong tran sau Tab Right phai bat dau tai le trai 60.00pt, khong nhay vao Tab Left.";
            }
        } else if (scenario.scenario_identifier == "04_images_and_fail_visible_errors" ||
                   scenario.scenario_identifier == "04_images_and_fail_visible_errors_reserve_blank") {
            if (document_output.output_pages.size() < 2) {
                return "Kich ban 04/04b phai co it nhat 2 trang.";
            }
            const CoreLogic::OutputPage& page2 = document_output.output_pages[1];
            bool found_tab_fallback_col_b = false;
            float col_a_baseline_y = -1.0f;
            for (const CoreLogic::OutputTextBlock& text_block : page2.text_blocks) {
                if (text_block.text_content == "Cột A") {
                    col_a_baseline_y = text_block.coordinate_y;
                }
                if (text_block.text_content.rfind("Cột B", 0) == 0 &&
                    std::fabs(text_block.coordinate_x - 96.0f) <= 1.0f) {
                    found_tab_fallback_col_b = true;
                }
            }
            if (!found_tab_fallback_col_b) {
                return "Kich ban 04/04b: 'Cột B' sau '\\t' phai nhay dung toi x = 96.00pt (margin_left 60 + 36).";
            }
            if (scenario.scenario_identifier == "04_images_and_fail_visible_errors_reserve_blank" &&
                scenario_04_substitute_output != nullptr &&
                scenario_04_substitute_output->output_pages.size() >= 2 &&
                col_a_baseline_y >= 0.0f) {
                float substitute_col_a_y = -1.0f;
                for (const CoreLogic::OutputTextBlock& sub_block :
                     scenario_04_substitute_output->output_pages[1].text_blocks) {
                    if (sub_block.text_content == "Cột A") {
                        substitute_col_a_y = sub_block.coordinate_y;
                        break;
                    }
                }
                if (substitute_col_a_y < 0.0f || std::fabs(col_a_baseline_y - substitute_col_a_y) > 0.5f) {
                    return "Kich ban 04b: Toa do Y cua 'Cột A' khong khop che do 04a (lech > 0.5pt).";
                }
            }
        } else if (scenario.scenario_identifier == "06_stress_and_adversarial") {
            if (document_output.output_pages.size() < 20 || document_output.output_pages.size() > 25) {
                return "Kich ban 06: Tong so trang (" + std::to_string(document_output.output_pages.size()) +
                    ") phai nam trong khoang 20-25 trang.";
            }
            const CoreLogic::OutputPage& page5 = document_output.output_pages[4];
            bool found_page5_inherited_fill = false;
            for (const CoreLogic::OutputRectangle& rect : page5.rectangle_blocks) {
                if (rect.fill_color == "#FEF2F2" && std::fabs(rect.width_in_points - 160.0f) <= 1.0f &&
                    rect.height_in_points >= 400.0f) {
                    found_page5_inherited_fill = true;
                }
            }
            if (!found_page5_inherited_fill) {
                return "Kich ban 06: Manh row_span=0 mo coi o trang 5 thieu nen '#FEF2F2' o cot trai.";
            }
        }
        return std::nullopt;
    }

} // namespace

int main() {
    const std::filesystem::path visual_reports_directory = resolve_visual_reports_directory();
    std::error_code directory_error;
    std::filesystem::create_directories(visual_reports_directory, directory_error);

    const std::filesystem::path harness_log_file_path = visual_reports_directory / "visual_harness.log";
    StandardErrorRedirectorGuard stderr_redirector_guard(harness_log_file_path);

    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Info,
        true,
        false
    );

    const std::filesystem::path sample_png_path =
        visual_reports_directory / "assets" / "valid_sample_image.png";
    if (!VisualHarness::generate_valid_sample_png_file(sample_png_path)) {
        std::cout << "[CoreVisualHarness ERROR] Khong the tao tep PNG mau tai: "
                  << sample_png_path.string() << "\n";
        return 1;
    }

    const std::vector<VisualHarness::VisualScenarioDefinition> scenarios =
        VisualHarness::build_all_visual_harness_scenarios(sample_png_path);

    CoreLogic::LayoutEngine layout_engine;
    VisualHarness::GeometryInvariantChecker geometry_checker;
    VisualHarness::SvgVisualReportWriter report_writer;

    std::vector<VisualHarness::ScenarioReportSummary> scenario_summaries;
    scenario_summaries.reserve(scenarios.size());

    bool all_scenarios_passed = true;
    CoreLogic::DocumentDataOutput cached_scenario_04_substitute_output;
    bool has_cached_scenario_04 = false;

    for (const VisualHarness::VisualScenarioDefinition& scenario : scenarios) {
        CoreLogic::LayoutLogger::get_global_logger_instance().log_info(
            "CoreVisualHarness",
            "=== Bat dau kich ban: " + scenario.scenario_identifier + " ==="
        );

        const CoreLogic::DocumentDataOutput document_output =
            layout_engine.calculate_document_layout(scenario.input_document, scenario.missing_font_policy);

        if (scenario.scenario_identifier == "04_images_and_fail_visible_errors") {
            cached_scenario_04_substitute_output = document_output;
            has_cached_scenario_04 = true;
        }

        VisualHarness::GeometryInvariantReport geometry_report =
            geometry_checker.validate_document_output(
                document_output,
                scenario.expect_no_unexpected_critical_errors,
                scenario.allow_intentional_oversized_overflow
            );

        if (const std::optional<std::string> functional_error = verify_scenario_functional_invariants(
                scenario,
                document_output,
                has_cached_scenario_04 ? &cached_scenario_04_substitute_output : nullptr
            )) {
            geometry_report.passed = false;
            VisualHarness::GeometryInvariantViolation functional_violation;
            functional_violation.page_index = 0;
            functional_violation.element_type = "FunctionalInvariant";
            functional_violation.element_index = 0;
            functional_violation.violation_message = *functional_error;
            geometry_report.violations.push_back(std::move(functional_violation));
        }

        const std::filesystem::path scenario_html_path =
            visual_reports_directory / (scenario.scenario_identifier + ".html");

        VisualHarness::ScenarioReportSummary summary;
        const bool html_written = report_writer.write_scenario_html_report(
            scenario,
            document_output,
            geometry_report,
            scenario_html_path,
            summary
        );

        if (!html_written) {
            std::cout << "[CoreVisualHarness ERROR] Khong the ghi bao cao HTML: "
                      << scenario_html_path.string() << "\n";
            all_scenarios_passed = false;
            continue;
        }

        std::cout << "[CoreVisualHarness] " << scenario.scenario_identifier
                  << " | Pages: " << summary.page_count
                  << " | Diagnostics(I=" << summary.info_count
                  << ", W=" << summary.warning_count
                  << ", E=" << summary.error_count
                  << ", C=" << summary.critical_count << ")"
                  << " | Geometry: " << (geometry_report.passed ? "PASS" : "FAIL") << "\n";

        if (!geometry_report.passed) {
            all_scenarios_passed = false;
            for (const VisualHarness::GeometryInvariantViolation& violation : geometry_report.violations) {
                std::cout << "  -> [VIOLATION] Page=" << violation.page_index
                          << " [" << violation.element_type << "#" << violation.element_index << "] "
                          << violation.violation_message << "\n";
            }
        }

        scenario_summaries.push_back(std::move(summary));
    }

    const std::filesystem::path index_html_path = visual_reports_directory / "index.html";
    if (!report_writer.write_index_html_report(scenario_summaries, index_html_path)) {
        std::cout << "[CoreVisualHarness ERROR] Khong the ghi index.html tai: "
                  << index_html_path.string() << "\n";
        return 1;
    }

    std::cout << "[CoreVisualHarness] Hoan tat xuat bao cao tai: " << index_html_path.string() << "\n";
    return all_scenarios_passed ? 0 : 1;
}
