#include "core/d2p/DocumentData.h"
#include "core/d2p/DocumentNormalizer.h"
#include "core/d2p/FontCatalogResolver.h"
#include "core/d2p/FreeTypeHarfBuzzMetricsProvider.h"
#include "core/d2p/IFontMetricsProvider.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/LayoutMeasurer.h"
#include "core/d2p/MeasuredDocument.h"
#include "core/d2p/NormalizedDocument.h"

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace {

    void require(bool condition, const char* failure_message) {
        if (!condition) {
            throw std::runtime_error(failure_message);
        }
    }

    std::size_t count_utf8_codepoints(const std::string& utf8_text) {
        std::size_t count = 0;
        std::size_t index = 0;
        while (index < utf8_text.size()) {
            const unsigned char lead = static_cast<unsigned char>(utf8_text[index]);
            std::size_t len = 1;
            if (lead < 0x80) len = 1;
            else if ((lead & 0xE0) == 0xC0) len = 2;
            else if ((lead & 0xF0) == 0xE0) len = 3;
            else if ((lead & 0xF8) == 0xF0) len = 4;
            if (index + len > utf8_text.size()) len = 1;
            index += len;
            ++count;
        }
        return count;
    }

    class MockFontMetricsProvider final : public CoreLogic::IFontMetricsProvider {
    private:
        std::set<std::string> available_families;

        bool find_target_family(
            const std::string& requested_family,
            CoreLogic::MissingFontPolicy policy,
            std::string& out_resolved_family,
            CoreLogic::FontResolutionStatus& out_status
        ) const {
            if (available_families.count(requested_family) > 0) {
                out_resolved_family = requested_family;
                out_status = CoreLogic::FontResolutionStatus::ExactMatch;
                return true;
            }
            if (policy == CoreLogic::MissingFontPolicy::ReserveBlankSpace) {
                out_status = CoreLogic::FontResolutionStatus::NotFound;
                return false;
            }
            if (requested_family == "Times New Roman" && available_families.count("Liberation Serif") > 0) {
                out_resolved_family = "Liberation Serif";
                out_status = CoreLogic::FontResolutionStatus::MetricCompatibleSubstitute;
                return true;
            }
            if (available_families.count("Noto Sans") > 0) {
                out_resolved_family = "Noto Sans";
                out_status = CoreLogic::FontResolutionStatus::FallbackDefault;
                return true;
            }
            out_status = CoreLogic::FontResolutionStatus::NotFound;
            return false;
        }

    public:
        void register_family(const std::string& family_name) {
            available_families.insert(family_name);
        }

        bool is_font_available(
            const std::string& font_family_name,
            bool /*is_bold*/,
            bool /*is_italic*/,
            CoreLogic::MissingFontPolicy missing_font_policy
        ) override {
            std::string resolved;
            CoreLogic::FontResolutionStatus status = CoreLogic::FontResolutionStatus::NotFound;
            return find_target_family(font_family_name, missing_font_policy, resolved, status);
        }

        CoreLogic::FontResolutionResult resolve_font(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            CoreLogic::MissingFontPolicy missing_font_policy
        ) override {
            CoreLogic::FontResolutionResult result;
            result.requested_family_name = font_family_name;
            std::string resolved;
            if (find_target_family(font_family_name, missing_font_policy, resolved, result.resolution_status)) {
                result.face_descriptor.resolved_family_name = resolved;
                result.face_descriptor.font_file_path = std::filesystem::path("/mock/" + resolved + ".ttf");
                result.face_descriptor.is_bold = is_bold;
                result.face_descriptor.is_italic = is_italic;
            } else {
                result.diagnostic_message = "Mock font missing: " + font_family_name;
            }
            return result;
        }

        CoreLogic::TextMeasurementResult measure_text_width_in_points(
            const std::string& text_content,
            const std::string& font_family_name,
            float font_size_in_points,
            bool /*is_bold*/,
            bool /*is_italic*/,
            float character_spacing_in_points,
            const std::string& /*language_tag*/,
            CoreLogic::MissingFontPolicy missing_font_policy
        ) override {
            CoreLogic::TextMeasurementResult result;
            if (font_size_in_points <= 0.0f) {
                result.is_valid = false;
                result.diagnostic_error_message = "Invalid font size";
                return result;
            }
            std::string resolved;
            if (!find_target_family(font_family_name, missing_font_policy, resolved, result.resolution_status)) {
                result.is_valid = false;
                result.diagnostic_error_message = "Missing font " + font_family_name;
                return result;
            }
            const std::size_t cp_count = count_utf8_codepoints(text_content);
            result.width_in_points =
                (font_size_in_points * 0.5f + character_spacing_in_points) * static_cast<float>(cp_count);
            result.resolved_font_family = resolved;
            result.resolved_font_file_path = "/mock/" + resolved + ".ttf";
            result.is_valid = true;
            return result;
        }

        CoreLogic::FontVerticalMetrics get_font_vertical_metrics(
            const std::string& font_family_name,
            float font_size_in_points,
            bool /*is_bold*/,
            bool /*is_italic*/,
            CoreLogic::MissingFontPolicy missing_font_policy
        ) override {
            CoreLogic::FontVerticalMetrics metrics;
            if (font_size_in_points <= 0.0f) {
                metrics.is_valid = false;
                return metrics;
            }
            std::string resolved;
            if (!find_target_family(font_family_name, missing_font_policy, resolved, metrics.resolution_status)) {
                metrics.is_valid = false;
                return metrics;
            }
            metrics.ascent_in_points = font_size_in_points * 0.8f;
            metrics.descent_in_points = -font_size_in_points * 0.2f;
            metrics.line_spacing_in_points = font_size_in_points * 1.2f;
            metrics.resolved_font_family = resolved;
            metrics.resolved_font_file_path = "/mock/" + resolved + ".ttf";
            metrics.is_valid = true;
            return metrics;
        }
    };

    CoreLogic::NormalizedTextRun make_normalized_run(
        const std::string& text,
        const std::string& font = "MockFont",
        float size = 10.0f
    ) {
        CoreLogic::NormalizedTextRun run;
        run.text_content = text;
        run.font_family = font;
        run.font_size = size;
        return run;
    }

    // Ca 1: Ngat dong, thut le va cat khoang trang cuoi dong khi can Center/Right
    void test_line_wrapping_indent_and_center_right() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);

        // Moi ky tu rong 5pt (size 10pt * 0.5). Container 100pt, indent_left=10, indent_right=10, first_line=10.
        // Dong 1: bat dau x=20, toi x=90 -> kha dung 70pt (14 ky tu).
        // "AAAA BBBB CCCC" = 14 ky tu = 70pt, nhung khoang trang thua khi ngat dong bi cat bo.
        CoreLogic::NormalizedParagraph paragraph;
        paragraph.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Right;
        paragraph.indent_left_in_points = 10.0f;
        paragraph.indent_right_in_points = 10.0f;
        paragraph.indent_first_line_in_points = 10.0f;
        paragraph.text_runs.push_back(make_normalized_run("AAAAAA BBBBBB CCCCCC"));

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured = measurer.measure_paragraph(paragraph, 100.0f, diagnostics);

        require(measured.measured_lines.size() == 2, "Expected 2 wrapped lines with indents applied.");
        // Dong 1: "AAAAAA BBBBBB" = 13 chars = 65pt; right limit = 90pt -> bat dau tai 90 - 65 = 25pt
        require(std::fabs(measured.measured_lines[0].line_content_width_in_points - 65.0f) < 0.01f,
                "Trailing space must be trimmed before computing line width.");
        const auto& line0_last = measured.measured_lines[0].text_fragments.back();
        require(std::fabs((line0_last.relative_coordinate_x + line0_last.measured_width_in_points) - 90.0f) < 0.01f,
                "Right-aligned line 1 must end flush at container_width - indent_right (90pt).");

        // Center alignment check
        paragraph.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
        paragraph.indent_first_line_in_points = 0.0f;
        paragraph.text_runs.clear();
        paragraph.text_runs.push_back(make_normalized_run("AAAA")); // width = 20pt, line width = 80pt (10..90)
        const CoreLogic::MeasuredParagraph centered = measurer.measure_paragraph(paragraph, 100.0f, diagnostics);
        require(centered.measured_lines.size() == 1, "Centered short paragraph must be 1 line.");
        // Start = 10 + (80 - 20)/2 = 40pt
        require(std::fabs(centered.measured_lines[0].text_fragments[0].relative_coordinate_x - 40.0f) < 0.01f,
                "Centered line must start at 40pt.");
    }

    // Ca 2: Justify va dong trong ('\n')
    void test_justify_and_empty_lines() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);

        CoreLogic::NormalizedParagraph paragraph;
        paragraph.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Justify;
        paragraph.text_runs.push_back(make_normalized_run("AAA BBB\nCCC DDD EEE FFF\n\n"));

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured = measurer.measure_paragraph(paragraph, 70.0f, diagnostics);
        // Line 0: "AAA BBB" (ends_with_hard_line_break=true -> NOT justified, width=35pt)
        // Line 1: "CCC DDD EEE" (55pt, wrapped -> JUSTIFIED to 70pt)
        // Line 2: "FFF" (ends_with_hard_line_break=true -> NOT justified)
        // Line 3: empty line from first '\n' trailing -> is_empty_line=true, height=12pt
        // Line 4: trailing empty line after second '\n' -> is_empty_line=true, height=12pt
        require(measured.measured_lines.size() == 5, "Expected 5 lines including hard breaks and empty lines.");
        require(measured.measured_lines[0].ends_with_hard_line_break, "Line 0 must end with hard line break.");
        require(std::fabs(measured.measured_lines[0].line_content_width_in_points - 35.0f) < 0.01f,
                "Line ending with hard break must NOT be justified.");
        require(std::fabs(measured.measured_lines[1].line_content_width_in_points - 70.0f) < 0.01f,
                "Wrapped non-final line must be justified to container width.");
        const auto& line1_last = measured.measured_lines[1].text_fragments.back();
        require(std::fabs((line1_last.relative_coordinate_x + line1_last.measured_width_in_points) - 70.0f) < 0.01f,
                "Justified line last word must reach right limit.");
        require(measured.measured_lines[3].is_empty_line &&
                measured.measured_lines[3].line_height_in_points > 0.0f,
                "Empty line must preserve positive line height.");
    }

    // Ca 3: Tab Stop trong luc ngat dong & Zero-Fallback
    void test_tab_stops_and_zero_fallback() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);

        CoreLogic::NormalizedParagraph tab_paragraph;
        tab_paragraph.has_valid_default_tab_stop = true;
        tab_paragraph.default_tab_stop_interval_in_points = 30.0f;
        tab_paragraph.sorted_tab_stops.push_back({ 60.0f, CoreLogic::TabStop::AlignmentType::Center, CoreLogic::TabStop::LeaderType::None });
        tab_paragraph.sorted_tab_stops.push_back({ 140.0f, CoreLogic::TabStop::AlignmentType::Decimal, CoreLogic::TabStop::LeaderType::None });
        tab_paragraph.sorted_tab_stops.push_back({ 190.0f, CoreLogic::TabStop::AlignmentType::Right, CoreLogic::TabStop::LeaderType::None });
        // "A" (5pt) -> \t to center at 60: "BBBB" (20pt) starts at 50..70
        // -> \t to decimal at 140: "12.34" ("12" = 10pt) starts at 130..155
        // -> \t to right at 190: "ZZ" (10pt) starts at 180..190
        tab_paragraph.text_runs.push_back(make_normalized_run("A\tBBBB\t12.34\tZZ"));

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured_tabs = measurer.measure_paragraph(tab_paragraph, 200.0f, diagnostics);
        require(measured_tabs.measured_lines.size() == 1, "Tab stops within 200pt must stay on 1 line.");
        const auto& frags = measured_tabs.measured_lines[0].text_fragments;
        require(frags.size() == 4, "Expected 4 tab-positioned fragments.");
        require(std::fabs(frags[1].relative_coordinate_x - 50.0f) < 0.01f, "Center tab fragment must start at 50pt.");
        require(std::fabs(frags[2].relative_coordinate_x - 130.0f) < 0.01f, "Decimal tab fragment must align dot at 140pt.");
        require(std::fabs(frags[3].relative_coordinate_x - 180.0f) < 0.01f, "Right tab fragment must end at 190pt.");

        CoreLogic::NormalizedParagraph leader_paragraph;
        leader_paragraph.has_valid_default_tab_stop = true;
        leader_paragraph.default_tab_stop_interval_in_points = 36.0f;
        leader_paragraph.sorted_tab_stops.push_back({
            50.0f,
            CoreLogic::TabStop::AlignmentType::Left,
            CoreLogic::TabStop::LeaderType::Dot
        });
        leader_paragraph.text_runs.push_back(make_normalized_run("A\tB"));
        std::vector<CoreLogic::LayoutDiagnosticRecord> leader_diagnostics;
        const CoreLogic::MeasuredParagraph measured_leader =
            measurer.measure_paragraph(leader_paragraph, 100.0f, leader_diagnostics);
        const auto& leader_fragments = measured_leader.measured_lines.front().text_fragments;
        require(leader_fragments.size() == 3, "Dotted tab leader must appear as a distinct measured fragment.");
        require(leader_fragments[1].rendered_text_content == "........." &&
                leader_fragments[1].extension_attributes.get_boolean_or("is_tab_leader_fragment", false),
                "Dotted tab leader must fill the gap and be marked as a separate fragment.");
        require(std::fabs(leader_fragments[1].relative_coordinate_x - 5.0f) < 0.01f,
                "Dotted tab leader must begin immediately after the preceding text.");

        for (const std::string& toc_style_id : { std::string("TOC1"), std::string("toc1") }) {
            CoreLogic::NormalizedParagraph toc_paragraph;
            toc_paragraph.style_identifier = toc_style_id;
            toc_paragraph.sorted_tab_stops.push_back({
                35.45f,
                CoreLogic::TabStop::AlignmentType::Left,
                CoreLogic::TabStop::LeaderType::None
            });
            toc_paragraph.sorted_tab_stops.push_back({
                200.0f,
                CoreLogic::TabStop::AlignmentType::Right,
                CoreLogic::TabStop::LeaderType::Dot
            });
            toc_paragraph.text_runs.push_back(make_normalized_run("\t22"));

            std::vector<CoreLogic::LayoutDiagnosticRecord> toc_diagnostics;
            const CoreLogic::MeasuredParagraph measured_toc =
                measurer.measure_paragraph(toc_paragraph, 220.0f, toc_diagnostics);
            require(measured_toc.measured_lines.size() == 1,
                    "TOC page number and leader must remain on one line.");
            const auto& toc_fragments = measured_toc.measured_lines.front().text_fragments;
            require(toc_fragments.size() == 2 &&
                    toc_fragments.front().extension_attributes.get_boolean_or("is_tab_leader_fragment", false),
                    "TOC tab must skip the empty left stop and create a leader to the right-aligned page number.");
            require(std::fabs(toc_fragments.front().relative_coordinate_x) < 0.01f &&
                    toc_fragments.back().rendered_text_content == "22" &&
                    std::fabs(toc_fragments.back().relative_coordinate_x - 190.0f) < 0.01f,
                    "TOC leader must fill from the line start and leave page number 22 right-aligned.");
        }

        // Fallback tab 36.0f + Error diagnostic khi thieu default_tab_stop va sorted_tab_stops
        CoreLogic::NormalizedParagraph no_tab_default_para;
        no_tab_default_para.has_valid_default_tab_stop = false;
        no_tab_default_para.text_runs.push_back(make_normalized_run("A\tB"));
        std::vector<CoreLogic::LayoutDiagnosticRecord> tab_errors;
        const CoreLogic::MeasuredParagraph bad_tab = measurer.measure_paragraph(no_tab_default_para, 200.0f, tab_errors);
        require(!bad_tab.measured_lines[0].is_line_valid, "Tab without default_tab_stop or tab_stops must invalidate line.");
        const auto& before_tab_fragment = bad_tab.measured_lines[0].text_fragments[0];
        const float x_before_tab_end = before_tab_fragment.relative_coordinate_x + before_tab_fragment.measured_width_in_points;
        require(bad_tab.measured_lines[0].text_fragments[1].relative_coordinate_x >= x_before_tab_end + 5.0f &&
                std::fabs(bad_tab.measured_lines[0].text_fragments[1].relative_coordinate_x - 36.0f) < 0.01f,
                "Fallback tab 36.0f must advance cursor past x_before_tab_end to 36.0f instead of sticking at 0pt.");
        require(!tab_errors.empty() && tab_errors[0].severity_level == CoreLogic::DiagnosticSeverityLevel::Error,
                "Missing default_tab_stop must record Error diagnostic.");

        // A retained Tab Right is resolved again from the continuation line's cursor.
        CoreLogic::NormalizedParagraph wrapping_right_tab_para;
        wrapping_right_tab_para.has_valid_default_tab_stop = true;
        wrapping_right_tab_para.default_tab_stop_interval_in_points = 36.0f;
        wrapping_right_tab_para.sorted_tab_stops.push_back({ 60.0f, CoreLogic::TabStop::AlignmentType::Left, CoreLogic::TabStop::LeaderType::None });
        wrapping_right_tab_para.sorted_tab_stops.push_back({ 180.0f, CoreLogic::TabStop::AlignmentType::Right, CoreLogic::TabStop::LeaderType::None });
        wrapping_right_tab_para.text_runs.push_back(make_normalized_run("02\tCol\tVeryLongRightAlignedTextThatMustWrapCleanly"));
        std::vector<CoreLogic::LayoutDiagnosticRecord> wrap_tab_diags;
        const CoreLogic::MeasuredParagraph wrapped_tab_para =
            measurer.measure_paragraph(wrapping_right_tab_para, 185.0f, wrap_tab_diags);
        require(wrapped_tab_para.measured_lines.size() >= 2,
                "Oversized Right-tab segment must wrap to the next line.");
        require(std::fabs(wrapped_tab_para.measured_lines[1].text_fragments.front().relative_coordinate_x - 60.0f) < 0.01f,
                "Retained tab must resolve to the next configured stop on the continuation line.");
    }

    // Ca 4: Chinh sach SubstituteWithWarning (khong lap Warning)
    void test_substitute_with_warning_policy() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("Liberation Serif");
        CoreLogic::LayoutMeasurer measurer(mock_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);

        CoreLogic::NormalizedParagraph paragraph;
        paragraph.text_runs.push_back(make_normalized_run("Mot Hai Ba Bon Nam", "Times New Roman", 12.0f));

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured = measurer.measure_paragraph(paragraph, 400.0f, diagnostics);

        std::size_t warning_count = 0;
        for (const auto& rec : diagnostics) {
            if (rec.severity_level == CoreLogic::DiagnosticSeverityLevel::Warning) {
                ++warning_count;
            }
        }
        require(warning_count == 1, "Font substitution must emit Warning exactly once across multiple words.");
        const auto& first_frag = measured.measured_lines[0].text_fragments[0];
        require(first_frag.is_layout_valid, "Substituted run must remain layout-valid.");
        require(first_frag.was_font_substituted, "was_font_substituted must be true.");
        require(first_frag.resolved_font_family == "Liberation Serif",
                "Times New Roman must substitute to metric-compatible Liberation Serif.");
    }

    // Ca 5: Chinh sach ReserveBlankSpace & du phong theo Unicode codepoint
    void test_reserve_blank_space_and_unicode_fallback() {
        MockFontMetricsProvider mock_provider; // khong dang ky font nao
        CoreLogic::LayoutMeasurer measurer(mock_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);

        // "tiếng Việt" = 10 codepoint (nhiều hơn 10 byte UTF-8), size 10pt -> fallback width = 10 * 0.5 * 10 = 50pt
        CoreLogic::NormalizedParagraph paragraph;
        paragraph.text_runs.push_back(make_normalized_run("tiếng Việt", "MissingFont", 10.0f));

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured = measurer.measure_paragraph(paragraph, 300.0f, diagnostics);

        require(measured.measured_lines.size() == 1, "Expected 1 line.");
        const auto& line = measured.measured_lines[0];
        require(!line.is_line_valid, "Line with all missing fonts must mark is_line_valid=false.");
        require(line.line_height_in_points >= 10.0f, "Line with all missing fonts must keep safe floor height > 0.");
        require(line.text_fragments.size() == 2, "Expected 2 word fragments ('tiếng' and 'Việt').");
        require(!line.text_fragments[0].is_layout_valid && !line.text_fragments[1].is_layout_valid,
                "Missing font fragments must have is_layout_valid=false.");
        // "tiếng" = 5 codepoints -> 25pt; "Việt" = 4 codepoints -> 20pt (không phải tính theo byte)
        require(std::fabs(line.text_fragments[0].measured_width_in_points - 25.0f) < 0.01f,
                "Fallback width for 'tiếng' must use 5 Unicode codepoints (25pt).");
        require(std::fabs(line.text_fragments[1].measured_width_in_points - 20.0f) < 0.01f,
                "Fallback width for 'Việt' must use 4 Unicode codepoints (20pt).");

        // Cắt từ siêu dài khi thiếu phông phải bảo toàn is_layout_valid = false
        CoreLogic::NormalizedParagraph long_para;
        long_para.text_runs.push_back(make_normalized_run("tiếngViệtDàiQuá", "MissingFont", 10.0f));
        const CoreLogic::MeasuredParagraph measured_long = measurer.measure_paragraph(long_para, 30.0f, diagnostics);
        require(measured_long.measured_lines.size() >= 2, "Oversized missing-font word must wrap.");
        for (const auto& m_line : measured_long.measured_lines) {
            for (const auto& frag : m_line.text_fragments) {
                require(!frag.is_layout_valid, "Chopped missing-font fragments must preserve is_layout_valid=false.");
            }
        }
    }

    // Ca 6: Thuoc tinh mo rong van ban & list marker
    void test_text_run_extensions_and_list_marker() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);

        CoreLogic::NormalizedParagraph paragraph;
        paragraph.indent_left_in_points = 36.0f;
        CoreLogic::ParagraphListProperties list_props;
        list_props.list_prefix_text = "1.";
        list_props.hanging_indent_in_points = 18.0f;
        paragraph.list_properties = list_props;

        CoreLogic::NormalizedTextRun all_caps_run = make_normalized_run("đặng", "MockFont", 10.0f);
        CoreLogic::TextRunDecorationProperties caps_decor;
        caps_decor.is_all_caps = true;
        all_caps_run.decoration_properties = caps_decor;

        CoreLogic::NormalizedTextRun small_caps_run = make_normalized_run("Ab", "MockFont", 10.0f);
        CoreLogic::TextRunDecorationProperties small_decor;
        small_decor.is_small_caps = true;
        small_caps_run.decoration_properties = small_decor;

        CoreLogic::NormalizedTextRun super_run = make_normalized_run("2", "MockFont", 10.0f);
        CoreLogic::TextRunDecorationProperties super_decor;
        super_decor.vertical_alignment = CoreLogic::VerticalAlignment::Superscript;
        super_decor.baseline_shift_in_points = 1.0f;
        super_run.decoration_properties = super_decor;

        paragraph.text_runs.push_back(all_caps_run);
        paragraph.text_runs.push_back(small_caps_run);
        paragraph.text_runs.push_back(super_run);

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured = measurer.measure_paragraph(paragraph, 300.0f, diagnostics);
        const auto& frags = measured.measured_lines[0].text_fragments;

        require(frags[0].is_list_marker_fragment && frags[0].rendered_text_content == "1.",
                "First fragment must be list marker.");
        require(std::fabs(frags[0].relative_coordinate_x - 18.0f) < 0.01f,
                "Marker x must equal indent_left - hanging_indent (18pt).");
        require(frags[1].rendered_text_content == "ĐẶNG",
                "is_all_caps must convert Vietnamese lowercase to uppercase.");
        // "Ab" splits into "A" (10pt) + "B" (8pt)
        require(frags[2].rendered_text_content == "A" && std::fabs(frags[2].effective_font_size_in_points - 10.0f) < 0.01f,
                "Small caps uppercase letter must stay 10pt.");
        require(frags[3].rendered_text_content == "B" && std::fabs(frags[3].effective_font_size_in_points - 8.0f) < 0.01f,
                "Small caps lowercase letter must scale to 0.8f (8pt).");
        require(std::fabs(frags[4].effective_font_size_in_points - 5.8f) < 0.01f,
                "Superscript must scale to 0.58f (5.8pt).");
        require(std::fabs(frags[4].baseline_offset_y_in_points - 4.5f) < 0.01f,
                "Superscript baseline offset must equal 0.35 * 10 + 1.0 = 4.5pt.");
    }

    // Ca 7: Bang 1-pass de quy, column_span, row_span va vertical_alignment
    void test_table_one_pass_spans_and_vertical_alignment() {
        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);

        CoreLogic::NormalizedTable table;
        table.grid_column_widths = { 100.0f, 100.0f };

        // Row 0: Cell 0 (row_span=2, Top, 4 lines = 48pt), Cell 1 (row_span=1, Bottom, 1 line = 12pt)
        CoreLogic::NormalizedTableRow row0;
        CoreLogic::NormalizedTableCell r0c0;
        r0c0.resolved_width_in_points = 100.0f;
        r0c0.row_span = 2;
        r0c0.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Top;
        CoreLogic::NormalizedParagraph tall_para;
        tall_para.text_runs.push_back(make_normalized_run("L1\nL2\nL3\nL4", "MockFont", 10.0f)); // 4 * 12 = 48pt
        // Chèn thêm bảng lồng bên trong r0c0 để kiểm tra đệ quy bảng lồng bảng + ảnh
        CoreLogic::NormalizedTable nested_table;
        nested_table.grid_column_widths = { 80.0f };
        CoreLogic::NormalizedTableRow nested_row;
        CoreLogic::NormalizedTableCell nested_cell;
        nested_cell.resolved_width_in_points = 80.0f;
        CoreLogic::NormalizedParagraph nested_para;
        nested_para.text_runs.push_back(make_normalized_run("Nested", "MockFont", 10.0f)); // 12pt
        nested_cell.cell_blocks.push_back({ nested_para });
        nested_row.table_cells.push_back(nested_cell);
        nested_table.table_rows.push_back(nested_row);

        CoreLogic::NormalizedImage nested_img;
        nested_img.image_file_path = "dummy.png";
        nested_img.resolved_width_in_points = 40.0f;
        nested_img.resolved_height_in_points = 20.0f;

        r0c0.cell_blocks.push_back({ tall_para });    // 48pt
        r0c0.cell_blocks.push_back({ nested_table }); // 12pt
        r0c0.cell_blocks.push_back({ nested_img });   // 20pt -> Tổng natural_cell_height = 80pt

        CoreLogic::NormalizedTableCell r0c1;
        r0c1.resolved_width_in_points = 100.0f;
        r0c1.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Bottom;
        CoreLogic::NormalizedParagraph short_para;
        short_para.text_runs.push_back(make_normalized_run("R0", "MockFont", 10.0f)); // 12pt
        r0c1.cell_blocks.push_back({ short_para });

        row0.table_cells.push_back(r0c0);
        row0.table_cells.push_back(r0c1);

        // Row 1: height=20pt (Auto) -> Lượt 1 row0=12pt, row1=12pt (tổng 24pt < 80pt) -> Lượt 2 bù 56pt vào row1 thành 68pt
        CoreLogic::NormalizedTableRow row1;
        CoreLogic::NormalizedTableCell r1c1;
        r1c1.resolved_width_in_points = 100.0f;
        r1c1.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Middle;
        CoreLogic::NormalizedParagraph r1_para;
        r1_para.text_runs.push_back(make_normalized_run("R1", "MockFont", 10.0f)); // 12pt
        r1c1.cell_blocks.push_back({ r1_para });
        row1.table_cells.push_back(r1c1);

        table.table_rows.push_back(row0);
        table.table_rows.push_back(row1);

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredTable measured = measurer.measure_table(table, 400.0f, 800.0f, diagnostics);

        require(measured.measured_rows.size() == 2, "Measured table must have 2 rows.");
        require(std::fabs(measured.measured_rows[0].resolved_row_height_in_points - 12.0f) < 0.01f,
                "Row 0 height must stay 12pt.");
        require(std::fabs(measured.measured_rows[1].resolved_row_height_in_points - 68.0f) < 0.01f,
                "Row 1 must expand by 56pt to accommodate row_span=2 cell (80pt total).");
        require(measured.measured_rows[1].has_active_row_span_continuation,
                "Row 1 must flag has_active_row_span_continuation=true.");
        require(measured.measured_rows[0].measured_cells[0].measured_blocks.size() == 3,
                "Cell must contain measured paragraph, nested table, and nested image.");
        require(std::fabs(measured.measured_rows[0].measured_cells[0].content_vertical_offset_y_in_points - 0.0f) < 0.01f,
                "Top alignment offset must be 0.");
        require(std::fabs(measured.measured_rows[0].measured_cells[1].content_vertical_offset_y_in_points - 0.0f) < 0.01f,
                "Bottom alignment offset when cell fills row0 height (12-12) is 0.");
        // Row 1 height = 68pt, r1c1 natural height = 12pt -> Middle offset = (68 - 12) / 2 = 28pt
        require(std::fabs(measured.measured_rows[1].measured_cells[0].content_vertical_offset_y_in_points - 28.0f) < 0.01f,
                "Middle vertical alignment offset must be (68 - 12) / 2 = 28pt.");
    }

    // Ca 8: Anh thuong, anh floating va luat Fail-Visible
    void test_image_flow_floating_and_fail_visible() {
        MockFontMetricsProvider mock_provider;
        CoreLogic::LayoutMeasurer measurer(mock_provider);
        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;

        CoreLogic::NormalizedImage oversized_image;
        oversized_image.image_file_path = "wide.png";
        oversized_image.resolved_width_in_points = 400.0f;
        oversized_image.resolved_height_in_points = 200.0f;
        oversized_image.resolved_space_before_in_points = 10.0f;
        oversized_image.resolved_space_after_in_points = 10.0f;
        oversized_image.image_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;

        const CoreLogic::MeasuredImage scaled = measurer.measure_image(oversized_image, 200.0f, 500.0f, diagnostics);
        require(std::fabs(scaled.measured_width_in_points - 200.0f) < 0.01f &&
                std::fabs(scaled.measured_height_in_points - 100.0f) < 0.01f,
                "Oversized image must scale proportionally to fit width.");
        require(std::fabs(scaled.total_flow_height_in_points - 120.0f) < 0.01f,
                "Flow image must include space_before + height + space_after.");

        CoreLogic::NormalizedImage floating_image = oversized_image;
        floating_image.is_floating = true;
        CoreLogic::FloatingImageProperties float_props;
        float_props.wrap_type = CoreLogic::InputImage::WrapType::Square;
        float_props.offset_x_in_points = 55.0f;
        floating_image.floating_properties = float_props;
        const CoreLogic::MeasuredImage floated = measurer.measure_image(floating_image, 500.0f, 500.0f, diagnostics);
        require(std::fabs(floated.total_flow_height_in_points - 0.0f) < 0.01f,
                "Floating image must have total_flow_height_in_points == 0.0f.");
        require(std::fabs(floated.relative_coordinate_x - 0.0f) < 0.01f,
                "Floating image relative_coordinate_x must stay 0.0f (anchor X).");
        require(floated.floating_properties.has_value() &&
                std::fabs(floated.floating_properties->offset_x_in_points - 55.0f) < 0.01f,
                "Floating image must preserve offset_x_in_points.");

        CoreLogic::NormalizedImage missing_file_image;
        missing_file_image.image_file_path = "/nonexistent.png";
        missing_file_image.resolved_width_in_points = 120.0f;
        missing_file_image.resolved_height_in_points = 80.0f;
        missing_file_image.is_image_file_valid = false;
        missing_file_image.are_dimensions_valid = true;
        missing_file_image.is_layout_valid = false;
        missing_file_image.diagnostic_error_message = "Missing file";

        const CoreLogic::MeasuredImage placeholder = measurer.measure_image(missing_file_image, 400.0f, 400.0f, diagnostics);
        require(!placeholder.is_layout_valid, "Fail-Visible missing image must remain is_layout_valid=false.");
        require(std::fabs(placeholder.measured_width_in_points - 120.0f) < 0.01f &&
                std::fabs(placeholder.measured_height_in_points - 80.0f) < 0.01f,
                "Fail-Visible missing image must preserve placeholder dimensions.");
    }

    // Ca 9: Bao toan DynamicAttributeContainer tu Pha 1 qua Pha 2
    void test_dynamic_attribute_container_passthrough() {
        CoreLogic::DocumentDataInput input_doc;
        input_doc.page_setup.page_width_in_points = 595.28f;
        input_doc.page_setup.page_height_in_points = 841.89f;
        input_doc.page_setup.margin_left_in_points = 72.0f;
        input_doc.page_setup.margin_right_in_points = 72.0f;
        input_doc.page_setup.margin_top_in_points = 72.0f;
        input_doc.page_setup.margin_bottom_in_points = 72.0f;
        input_doc.extension_attributes["doc_key"] = std::string("alpha");

        CoreLogic::InputParagraph paragraph;
        paragraph.paragraph_format.extension_attributes["para_num"] = 99;
        CoreLogic::InputTextRun run;
        run.text_content = "Attr";
        run.font_family = "MockFont";
        run.font_size = 12.0f;
        run.extension_attributes["run_flag"] = true;
        paragraph.text_runs.push_back(run);
        input_doc.document_blocks.push_back({ paragraph });

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument normalized = normalizer.normalize_document(input_doc);

        MockFontMetricsProvider mock_provider;
        mock_provider.register_family("MockFont");
        CoreLogic::LayoutMeasurer measurer(mock_provider);
        const CoreLogic::MeasuredDocument measured = measurer.measure_document(normalized);

        require(measured.extension_attributes.get_string_or("doc_key", "") == "alpha",
                "Document extension attributes must pass through Phase 2.");
        const auto& out_para = std::get<CoreLogic::MeasuredParagraph>(
            measured.sections[0].measured_body_blocks[0].block_element
        );
        require(out_para.extension_attributes.get_integer_or("para_num", 0) == 99,
                "Paragraph extension attributes must pass through Phase 2.");
        require(out_para.measured_lines[0].text_fragments[0].extension_attributes.get_boolean_or("run_flag", false),
                "TextRun extension attributes must pass through Phase 2.");
    }

    // Ca 10: Tich hop that FreeTypeHarfBuzzMetricsProvider + FontCatalogResolver
    void test_real_freetype_harfbuzz_and_bootstrap_gates() {
        CoreLogic::FontCatalogResolver& resolver =
            CoreLogic::FontCatalogResolver::get_global_font_catalog_resolver_instance();
        resolver.force_refresh_catalog();

        const std::size_t indexed_count = resolver.get_indexed_font_count();
        require(indexed_count > 0, "Real FontCatalogResolver must index at least 1 font.");

        const std::filesystem::path assets_dir = resolver.get_assets_fonts_directory_path();
        require(!assets_dir.empty() && std::filesystem::exists(assets_dir / "NotoSans-Regular.ttf"),
                "Bundled assets/fonts directory must be resolved.");
        require(!std::filesystem::exists(assets_dir / "font_catalog_cache.txt"),
                "Bundled assets/fonts directory must not contain font_catalog_cache.txt.");

        const std::filesystem::path cache_file = resolver.get_disk_cache_file_path();
        require(std::filesystem::exists(cache_file), "Cache file font_catalog_cache.txt must be created.");

        {
            std::ifstream cache_stream(cache_file);
            std::string line1;
            std::string line2;
            require(std::getline(cache_stream, line1) && std::getline(cache_stream, line2),
                    "Cache file must contain header lines.");
            require(line1.rfind("#PLATFORM=", 0) == 0, "Cache header line 1 must start with #PLATFORM=.");
            require(line2 == "#CACHE_VERSION=3", "Cache header line 2 must be #CACHE_VERSION=3.");
        }

        const CoreLogic::FontResolutionResult noto_regular_result = resolver.resolve_font_with_fallback(
            "Noto Sans",
            false,
            false,
            false
        );
        require(noto_regular_result.resolution_status == CoreLogic::FontResolutionStatus::ExactMatch &&
                noto_regular_result.face_descriptor.font_file_path.filename().string() == "NotoSans-Regular.ttf",
                "Regular Noto Sans must resolve to NotoSans-Regular.ttf.");

        const std::vector<std::string> missing_groups = resolver.get_missing_common_font_families();
        const bool pack_ready = resolver.has_common_font_pack_ready();
        require(pack_ready == missing_groups.empty(),
                "has_common_font_pack_ready must match emptiness of get_missing_common_font_families.");

        CoreLogic::FreeTypeHarfBuzzMetricsProvider real_provider;
        const CoreLogic::TextMeasurementResult width_result = real_provider.measure_text_width_in_points(
            "Tiếng Việt có dấu Đặng Thái Sơn",
            "Noto Sans",
            12.0f,
            false,
            false,
            0.0f,
            "vi",
            CoreLogic::MissingFontPolicy::SubstituteWithWarning
        );
        require(width_result.is_valid && width_result.width_in_points > 50.0f,
                "HarfBuzz Vietnamese measurement with Noto Sans must produce positive width.");

        const CoreLogic::FontVerticalMetrics vertical_result = real_provider.get_font_vertical_metrics(
            "Noto Sans",
            12.0f,
            false,
            false,
            CoreLogic::MissingFontPolicy::SubstituteWithWarning
        );
        require(vertical_result.is_valid &&
                vertical_result.ascent_in_points > 0.0f &&
                vertical_result.descent_in_points <= 0.0f &&
                vertical_result.line_spacing_in_points > 0.0f,
                "FreeType vertical metrics must produce positive ascent/line_spacing and non-positive descent.");

        const CoreLogic::FontResolutionResult liberation_serif_result = resolver.resolve_font_with_fallback(
            "Liberation Serif",
            false,
            false,
            false
        );
        require(liberation_serif_result.resolution_status == CoreLogic::FontResolutionStatus::ExactMatch &&
                liberation_serif_result.face_descriptor.font_file_path.filename().string() ==
                    "LiberationSerif-Regular.ttf",
                "Bundled Liberation Serif must resolve to LiberationSerif-Regular.ttf.");
        const CoreLogic::FontVerticalMetrics liberation_serif_metrics = real_provider.get_font_vertical_metrics(
            "Liberation Serif",
            12.0f,
            false,
            false,
            CoreLogic::MissingFontPolicy::SubstituteWithWarning
        );
        require(liberation_serif_metrics.is_valid &&
                std::fabs(liberation_serif_metrics.ascent_in_points - (1825.0f * 12.0f / 2048.0f)) < 0.02f &&
                std::fabs(liberation_serif_metrics.descent_in_points - (-443.0f * 12.0f / 2048.0f)) < 0.02f &&
                std::fabs(liberation_serif_metrics.line_spacing_in_points -
                          ((1825.0f + 443.0f) * 12.0f / 2048.0f)) < 0.02f,
                "Liberation Serif vertical metrics must use OS/2 Windows metrics.");

        const CoreLogic::FontResolutionResult stix_math_result = resolver.resolve_font_with_fallback(
            "STIX Two Math",
            false,
            false,
            false
        );
        require(stix_math_result.resolution_status == CoreLogic::FontResolutionStatus::ExactMatch &&
                stix_math_result.face_descriptor.font_file_path.filename().string() ==
                    "STIXTwoMath-Regular.ttf",
                "Bundled STIX Two Math must resolve to STIXTwoMath-Regular.ttf.");
        const CoreLogic::FontVerticalMetrics stix_math_metrics = real_provider.get_font_vertical_metrics(
            "STIX Two Math",
            12.0f,
            false,
            false,
            CoreLogic::MissingFontPolicy::SubstituteWithWarning
        );
        require(stix_math_metrics.is_valid &&
                std::fabs(stix_math_metrics.ascent_in_points - (762.0f * 12.0f / 1000.0f)) < 0.02f &&
                std::fabs(stix_math_metrics.descent_in_points - (-238.0f * 12.0f / 1000.0f)) < 0.02f &&
                std::fabs(stix_math_metrics.line_spacing_in_points -
                          ((762.0f + 238.0f + 250.0f) * 12.0f / 1000.0f)) < 0.02f,
                "STIX Two Math vertical metrics must use OS/2 typographic metrics.");

        // Kiểm tra đo qua LayoutMeasurer với provider thật
        CoreLogic::LayoutMeasurer real_measurer(real_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::NormalizedParagraph real_para;
        real_para.text_runs.push_back(make_normalized_run("Tiếng Việt ă â ê ô ơ ư đ", "Noto Sans", 12.0f));
        std::vector<CoreLogic::LayoutDiagnosticRecord> real_diagnostics;
        const CoreLogic::MeasuredParagraph real_measured = real_measurer.measure_paragraph(real_para, 400.0f, real_diagnostics);
        require(!real_measured.measured_lines.empty() &&
                real_measured.measured_lines[0].line_height_in_points > 0.0f &&
                real_measured.measured_lines[0].line_content_width_in_points > 0.0f,
                "LayoutMeasurer with real FreeTypeHarfBuzzMetricsProvider must measure Vietnamese text cleanly.");
    }

    // Ca 11: ReserveBlankSpace giu nguyen nhip chieu cao dong bang SubstituteWithWarning (sai so <= 0.5pt)
    void test_reserve_blank_space_preserves_vertical_rhythm() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider real_provider;
        CoreLogic::LayoutMeasurer substitute_measurer(real_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::LayoutMeasurer reserve_measurer(real_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);

        CoreLogic::NormalizedParagraph ghost_font_paragraph;
        ghost_font_paragraph.line_spacing_multiplier = 1.0f;
        ghost_font_paragraph.text_runs.push_back(make_normalized_run("Ghost font line", "NonExistentGhostFont_999", 11.0f));

        std::vector<CoreLogic::LayoutDiagnosticRecord> sub_diags;
        std::vector<CoreLogic::LayoutDiagnosticRecord> reserve_diags;
        const CoreLogic::MeasuredParagraph sub_measured =
            substitute_measurer.measure_paragraph(ghost_font_paragraph, 400.0f, sub_diags);
        const CoreLogic::MeasuredParagraph reserve_measured =
            reserve_measurer.measure_paragraph(ghost_font_paragraph, 400.0f, reserve_diags);

        require(!sub_measured.measured_lines.empty() && !reserve_measured.measured_lines.empty(),
                "Both policies must produce measured lines.");
        require(std::fabs(sub_measured.measured_lines[0].line_height_in_points -
                          reserve_measured.measured_lines[0].line_height_in_points) <= 0.5f,
                "ReserveBlankSpace line height must match SubstituteWithWarning within 0.5pt.");
        require(!reserve_measured.measured_lines[0].is_line_valid &&
                !reserve_measured.measured_lines[0].text_fragments[0].is_layout_valid,
                "ReserveBlankSpace must keep invalid validity flags while preserving line height.");
    }

} // namespace

int main() {
    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Off,
        false,
        false
    );

    try {
        test_line_wrapping_indent_and_center_right();
        test_justify_and_empty_lines();
        test_tab_stops_and_zero_fallback();
        test_substitute_with_warning_policy();
        test_reserve_blank_space_and_unicode_fallback();
        test_text_run_extensions_and_list_marker();
        test_table_one_pass_spans_and_vertical_alignment();
        test_image_flow_floating_and_fail_visible();
        test_dynamic_attribute_container_passthrough();
        test_real_freetype_harfbuzz_and_bootstrap_gates();
        test_reserve_blank_space_preserves_vertical_rhythm();
        std::cout << "CoreMeasurerTests passed (11/11).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "CoreMeasurerTests failure: " << error.what() << '\n';
        return 1;
    }
}
