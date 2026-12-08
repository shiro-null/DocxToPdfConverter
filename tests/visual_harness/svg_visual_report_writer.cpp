#include "SvgVisualReportWriter.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace VisualHarness {

    namespace {

        std::string escape_xml_and_html(const std::string& raw_text) {
            std::string escaped;
            escaped.reserve(raw_text.size());
            for (char character : raw_text) {
                switch (character) {
                    case '&':
                        escaped += "&amp;";
                        break;
                    case '<':
                        escaped += "&lt;";
                        break;
                    case '>':
                        escaped += "&gt;";
                        break;
                    case '"':
                        escaped += "&quot;";
                        break;
                    case '\'':
                        escaped += "&#39;";
                        break;
                    default:
                        escaped.push_back(character);
                        break;
                }
            }
            return escaped;
        }

        std::string encode_file_path_to_file_uri(const std::string& raw_file_path) {
            if (raw_file_path.empty()) {
                return "";
            }

            std::filesystem::path filesystem_path(raw_file_path);
            std::error_code absolute_error;
            const std::filesystem::path absolute_path = std::filesystem::absolute(filesystem_path, absolute_error);
            std::string generic_path = absolute_error
                ? filesystem_path.generic_string()
                : absolute_path.lexically_normal().generic_string();

            if (!generic_path.empty() && generic_path[0] != '/') {
                generic_path.insert(generic_path.begin(), '/');
            }

            std::ostringstream uri_stream;
            uri_stream << "file://";
            for (unsigned char byte_value : generic_path) {
                if ((byte_value >= 'a' && byte_value <= 'z') ||
                    (byte_value >= 'A' && byte_value <= 'Z') ||
                    (byte_value >= '0' && byte_value <= '9') ||
                    byte_value == '/' || byte_value == '-' || byte_value == '_' ||
                    byte_value == '.' || byte_value == '~' || byte_value == ':') {
                    uri_stream << static_cast<char>(byte_value);
                } else {
                    uri_stream << '%'
                               << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
                               << static_cast<unsigned int>(byte_value)
                               << std::dec;
                }
            }
            return uri_stream.str();
        }

        std::string normalize_css_color(const std::string& raw_color, const std::string& fallback_color) {
            if (raw_color.empty()) {
                return fallback_color;
            }

            std::string lowercase_color = raw_color;
            for (char& character : lowercase_color) {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }
            if (lowercase_color == "auto") {
                return fallback_color;
            }

            if (raw_color.size() == 6U) {
                bool all_hex = true;
                for (char character : raw_color) {
                    if (std::isxdigit(static_cast<unsigned char>(character)) == 0) {
                        all_hex = false;
                        break;
                    }
                }
                if (all_hex) {
                    return "#" + raw_color;
                }
            }
            return raw_color;
        }

        std::string format_float(float value) {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::fixed << std::setprecision(2) << value;
            return stream.str();
        }

        std::string severity_level_to_string(CoreLogic::DiagnosticSeverityLevel severity_level) {
            switch (severity_level) {
                case CoreLogic::DiagnosticSeverityLevel::Information:
                    return "Information";
                case CoreLogic::DiagnosticSeverityLevel::Warning:
                    return "Warning";
                case CoreLogic::DiagnosticSeverityLevel::Error:
                    return "Error";
                case CoreLogic::DiagnosticSeverityLevel::Critical:
                    return "Critical";
            }
            return "Unknown";
        }

        std::string severity_css_class(CoreLogic::DiagnosticSeverityLevel severity_level) {
            switch (severity_level) {
                case CoreLogic::DiagnosticSeverityLevel::Information:
                    return "sev-info";
                case CoreLogic::DiagnosticSeverityLevel::Warning:
                    return "sev-warn";
                case CoreLogic::DiagnosticSeverityLevel::Error:
                    return "sev-error";
                case CoreLogic::DiagnosticSeverityLevel::Critical:
                    return "sev-critical";
            }
            return "sev-info";
        }

        std::string origin_label(CoreLogic::ContentBlockOrigin block_origin) {
            switch (block_origin) {
                case CoreLogic::ContentBlockOrigin::DocumentBody:
                    return "Body";
                case CoreLogic::ContentBlockOrigin::HeaderBand:
                    return "Header";
                case CoreLogic::ContentBlockOrigin::FooterBand:
                    return "Footer";
            }
            return "Body";
        }

        std::string origin_overlay_color(CoreLogic::ContentBlockOrigin block_origin) {
            switch (block_origin) {
                case CoreLogic::ContentBlockOrigin::DocumentBody:
                    return "#0f766e";
                case CoreLogic::ContentBlockOrigin::HeaderBand:
                    return "#7c3aed";
                case CoreLogic::ContentBlockOrigin::FooterBand:
                    return "#d97706";
            }
            return "#0f766e";
        }

        const CoreLogic::PageSetup* resolve_matching_page_setup(
            const std::vector<CoreLogic::PageSetup>& section_page_setups,
            const CoreLogic::OutputPage& output_page
        ) {
            if (section_page_setups.empty()) {
                return nullptr;
            }
            for (const CoreLogic::PageSetup& candidate_setup : section_page_setups) {
                if (std::fabs(candidate_setup.page_width_in_points - output_page.page_width_in_points) <= 1.0f &&
                    std::fabs(candidate_setup.page_height_in_points - output_page.page_height_in_points) <= 1.0f) {
                    return &candidate_setup;
                }
            }
            return &section_page_setups.front();
        }

        std::vector<std::string> wrap_utf8_text_by_character_limit(
            const std::string& input_text,
            std::size_t maximum_characters_per_line
        ) {
            std::vector<std::string> wrapped_lines;
            if (input_text.empty() || maximum_characters_per_line == 0) {
                return wrapped_lines;
            }

            std::string current_line;
            std::size_t current_character_count = 0;
            std::size_t byte_index = 0;

            while (byte_index < input_text.size()) {
                const unsigned char lead_byte = static_cast<unsigned char>(input_text[byte_index]);
                std::size_t sequence_length = 1;
                if (lead_byte < 0x80) {
                    sequence_length = 1;
                } else if ((lead_byte & 0xE0) == 0xC0) {
                    sequence_length = 2;
                } else if ((lead_byte & 0xF0) == 0xE0) {
                    sequence_length = 3;
                } else if ((lead_byte & 0xF8) == 0xF0) {
                    sequence_length = 4;
                }
                sequence_length = std::min(sequence_length, input_text.size() - byte_index);

                current_line.append(input_text, byte_index, sequence_length);
                byte_index += sequence_length;
                ++current_character_count;

                if (current_character_count >= maximum_characters_per_line) {
                    wrapped_lines.push_back(std::move(current_line));
                    current_line.clear();
                    current_character_count = 0;
                }
            }

            if (!current_line.empty()) {
                wrapped_lines.push_back(std::move(current_line));
            }
            return wrapped_lines;
        }

        struct FontFaceKey {
            std::string font_file_path;
            bool is_bold = false;
            bool is_italic = false;

            bool operator<(const FontFaceKey& other) const {
                return std::tie(font_file_path, is_bold, is_italic) <
                       std::tie(other.font_file_path, other.is_bold, other.is_italic);
            }
        };

    } // namespace

    bool SvgVisualReportWriter::write_scenario_html_report(
        const VisualScenarioDefinition& scenario,
        const CoreLogic::DocumentDataOutput& document_output,
        const GeometryInvariantReport& geometry_report,
        const std::filesystem::path& output_html_path,
        ScenarioReportSummary& output_summary
    ) const {
        output_summary = ScenarioReportSummary();
        output_summary.scenario_identifier = scenario.scenario_identifier;
        output_summary.scenario_title = scenario.scenario_title;
        output_summary.scenario_description = scenario.scenario_description;
        output_summary.html_file_name = output_html_path.filename().string();
        output_summary.page_count = document_output.output_pages.size();
        output_summary.geometry_passed = geometry_report.passed;
        output_summary.geometry_violation_count = geometry_report.violations.size();

        for (const CoreLogic::LayoutDiagnosticRecord& record : document_output.diagnostic_records) {
            switch (record.severity_level) {
                case CoreLogic::DiagnosticSeverityLevel::Information:
                    ++output_summary.info_count;
                    break;
                case CoreLogic::DiagnosticSeverityLevel::Warning:
                    ++output_summary.warning_count;
                    break;
                case CoreLogic::DiagnosticSeverityLevel::Error:
                    ++output_summary.error_count;
                    break;
                case CoreLogic::DiagnosticSeverityLevel::Critical:
                    ++output_summary.critical_count;
                    break;
            }
        }

        std::map<FontFaceKey, std::string> registered_font_faces;
        for (const CoreLogic::OutputPage& page : document_output.output_pages) {
            for (const CoreLogic::OutputTextBlock& text_block : page.text_blocks) {
                if (!text_block.is_layout_valid || text_block.font_file_path.empty()) {
                    continue;
                }
                const FontFaceKey key { text_block.font_file_path, text_block.is_bold, text_block.is_italic };
                if (registered_font_faces.find(key) == registered_font_faces.end()) {
                    const std::string alias_name =
                        "VisualHarnessFont_" + std::to_string(registered_font_faces.size());
                    registered_font_faces.emplace(key, alias_name);
                }
            }
        }

        std::ostringstream html_stream;
        html_stream.imbue(std::locale::classic());

        html_stream << "<!DOCTYPE html>\n<html lang=\"vi\">\n<head>\n"
                    << "<meta charset=\"UTF-8\">\n"
                    << "<title>" << escape_xml_and_html(scenario.scenario_title) << " — CoreVisualHarness</title>\n"
                    << "<style>\n";

        for (const auto& [face_key, alias_name] : registered_font_faces) {
            html_stream << "@font-face {\n"
                        << "  font-family: '" << escape_xml_and_html(alias_name) << "';\n"
                        << "  src: url('" << escape_xml_and_html(encode_file_path_to_file_uri(face_key.font_file_path)) << "');\n"
                        << "  font-weight: " << (face_key.is_bold ? "bold" : "normal") << ";\n"
                        << "  font-style: " << (face_key.is_italic ? "italic" : "normal") << ";\n"
                        << "}\n";
        }

        html_stream << R"CSS(
body {
  margin: 0;
  padding: 24px;
  background: #e2e8f0;
  color: #0f172a;
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
}
.toolbar {
  position: sticky;
  top: 0;
  z-index: 100;
  background: #0f172a;
  color: #f8fafc;
  padding: 14px 20px;
  border-radius: 10px;
  margin-bottom: 20px;
  display: flex;
  flex-wrap: wrap;
  justify-content: space-between;
  align-items: center;
  gap: 12px;
  box-shadow: 0 4px 16px rgba(15, 23, 42, 0.25);
}
.toolbar h1 {
  margin: 0 0 4px 0;
  font-size: 18px;
}
.toolbar p {
  margin: 0;
  font-size: 13px;
  color: #cbd5e1;
}
.toolbar-controls {
  display: flex;
  align-items: center;
  gap: 14px;
  flex-wrap: wrap;
}
.toolbar a {
  color: #38bdf8;
  text-decoration: none;
  font-weight: 600;
}
.toggle-label {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  background: #1e293b;
  padding: 6px 12px;
  border-radius: 6px;
  cursor: pointer;
  font-size: 13px;
}
.badge {
  display: inline-block;
  padding: 4px 10px;
  border-radius: 999px;
  font-size: 12px;
  font-weight: 700;
}
.badge-pass { background: #16a34a; color: #ffffff; }
.badge-fail { background: #dc2626; color: #ffffff; }
.pages-container {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 24px;
}
.page-wrapper {
  background: #cbd5e1;
  padding: 8px;
  border-radius: 6px;
}
.page-caption {
  font-size: 12px;
  font-weight: 600;
  color: #334155;
  margin-bottom: 6px;
}
svg.pdf-page-svg {
  display: block;
  box-shadow: 0 6px 20px rgba(15, 23, 42, 0.2);
  background: #ffffff;
}
body.debug-overlay-hidden .debug-overlay-layer {
  display: none;
}
.panel {
  background: #ffffff;
  border-radius: 10px;
  padding: 18px 20px;
  margin-top: 24px;
  box-shadow: 0 2px 10px rgba(15, 23, 42, 0.08);
}
.panel h2 {
  margin-top: 0;
  font-size: 16px;
  border-bottom: 1px solid #e2e8f0;
  padding-bottom: 8px;
}
table.diag-table {
  width: 100%;
  border-collapse: collapse;
  font-size: 13px;
}
table.diag-table th, table.diag-table td {
  text-align: left;
  padding: 8px 10px;
  border-bottom: 1px solid #e2e8f0;
  vertical-align: top;
}
table.diag-table th {
  background: #f8fafc;
  color: #334155;
}
.sev-info { color: #0284c7; font-weight: 600; }
.sev-warn { color: #d97706; font-weight: 600; }
.sev-error { color: #dc2626; font-weight: 700; }
.sev-critical { color: #991b1b; font-weight: 800; background: #fee2e2; }
.legend {
  display: flex;
  flex-wrap: wrap;
  gap: 14px;
  font-size: 12px;
  margin-bottom: 16px;
  background: #ffffff;
  padding: 10px 14px;
  border-radius: 8px;
}
.legend-item { display: inline-flex; align-items: center; gap: 6px; }
.swatch { width: 14px; height: 14px; display: inline-block; border: 1px solid #475569; }
</style>
</head>
<body>
)CSS";

        html_stream << "<div class=\"toolbar\">\n"
                    << "  <div>\n"
                    << "    <h1>" << escape_xml_and_html(scenario.scenario_title) << "</h1>\n"
                    << "    <p>" << escape_xml_and_html(scenario.scenario_description) << "</p>\n"
                    << "  </div>\n"
                    << "  <div class=\"toolbar-controls\">\n"
                    << "    <a href=\"index.html\">&larr; Danh sách kịch bản</a>\n"
                    << "    <label class=\"toggle-label\">\n"
                    << "      <input type=\"checkbox\" id=\"toggle-debug-overlay\" checked />\n"
                    << "      <span>Hiện Debug Overlay</span>\n"
                    << "    </label>\n"
                    << "    <span class=\"badge " << (geometry_report.passed ? "badge-pass" : "badge-fail") << "\">"
                    << (geometry_report.passed ? "GEOMETRY PASS" : "GEOMETRY FAIL") << " ("
                    << output_summary.page_count << " trang)</span>\n"
                    << "  </div>\n"
                    << "</div>\n";

        html_stream << "<div class=\"legend\">\n"
                    << "  <span class=\"legend-item\"><span class=\"swatch\" style=\"border: 1.5px dashed #2563eb; background: transparent;\"></span> Lề nội dung (PageSetup)</span>\n"
                    << "  <span class=\"legend-item\"><span class=\"swatch\" style=\"border: 1px solid #0f766e; background: transparent;\"></span> Body</span>\n"
                    << "  <span class=\"legend-item\"><span class=\"swatch\" style=\"border: 1px solid #7c3aed; background: transparent;\"></span> HeaderBand</span>\n"
                    << "  <span class=\"legend-item\"><span class=\"swatch\" style=\"border: 1px solid #d97706; background: transparent;\"></span> FooterBand</span>\n"
                    << "  <span class=\"legend-item\"><span class=\"swatch\" style=\"border: 1.5px dashed #dc2626; background: rgba(220,38,38,0.08);\"></span> Khối lỗi Fail-Visible (is_layout_valid=false)</span>\n"
                    << "</div>\n";

        html_stream << "<div class=\"pages-container\">\n";

        for (std::size_t page_index = 0; page_index < document_output.output_pages.size(); ++page_index) {
            const CoreLogic::OutputPage& page = document_output.output_pages[page_index];
            const float page_width = page.page_width_in_points;
            const float page_height = page.page_height_in_points;

            html_stream << "<div class=\"page-wrapper\">\n"
                        << "  <div class=\"page-caption\">Trang " << (page_index + 1U)
                        << " / " << document_output.output_pages.size()
                        << " (" << format_float(page_width) << " &times; " << format_float(page_height) << " pt)</div>\n"
                        << "  <svg class=\"pdf-page-svg\" xmlns=\"http://www.w3.org/2000/svg\" "
                        << "width=\"" << format_float(page_width) << "pt\" "
                        << "height=\"" << format_float(page_height) << "pt\" "
                        << "viewBox=\"0 0 " << format_float(page_width) << " " << format_float(page_height) << "\">\n";

            // 1. Nền giấy trắng của trang
            html_stream << "    <rect x=\"0\" y=\"0\" width=\"" << format_float(page_width)
                        << "\" height=\"" << format_float(page_height) << "\" fill=\"#ffffff\" />\n";

            // 2. rectangle_blocks (giữ nguyên thứ tự mảng từ Core)
            for (const CoreLogic::OutputRectangle& rectangle : page.rectangle_blocks) {
                const float svg_y = page_height - (rectangle.coordinate_y + rectangle.height_in_points);
                const std::string fill_color = normalize_css_color(rectangle.fill_color, "none");
                html_stream << "    <rect x=\"" << format_float(rectangle.coordinate_x)
                            << "\" y=\"" << format_float(svg_y)
                            << "\" width=\"" << format_float(rectangle.width_in_points)
                            << "\" height=\"" << format_float(rectangle.height_in_points)
                            << "\" fill=\"" << escape_xml_and_html(fill_color) << "\" />\n";
            }

            // 3. image_blocks
            for (std::size_t image_index = 0; image_index < page.image_blocks.size(); ++image_index) {
                const CoreLogic::OutputImage& image = page.image_blocks[image_index];
                const float svg_y = page_height - (image.coordinate_y + image.height_in_points);
                if (image.is_layout_valid) {
                    const std::string image_uri = encode_file_path_to_file_uri(image.image_file_path);
                    html_stream << "    <image href=\"" << escape_xml_and_html(image_uri)
                                << "\" x=\"" << format_float(image.coordinate_x)
                                << "\" y=\"" << format_float(svg_y)
                                << "\" width=\"" << format_float(image.width_in_points)
                                << "\" height=\"" << format_float(image.height_in_points)
                                << "\" preserveAspectRatio=\"none\"";
                    if (std::fabs(image.rotation_degrees) > 0.001f) {
                        const float center_x = image.coordinate_x + (image.width_in_points * 0.5f);
                        const float center_y = svg_y + (image.height_in_points * 0.5f);
                        html_stream << " transform=\"rotate(" << format_float(image.rotation_degrees)
                                    << " " << format_float(center_x)
                                    << " " << format_float(center_y) << ")\"";
                    }
                    html_stream << " />\n";
                } else {
                    const std::string clip_identifier =
                        "fail_visible_image_clip_p" + std::to_string(page_index + 1U) +
                        "_i" + std::to_string(image_index);
                    const std::string error_text = image.diagnostic_error_message.empty()
                        ? std::string("Invalid Image")
                        : image.diagnostic_error_message;
                    const std::size_t maximum_characters_per_line = static_cast<std::size_t>(
                        std::max(8.0f, std::floor(std::max(0.0f, image.width_in_points - 8.0f) / 4.5f))
                    );
                    const std::vector<std::string> wrapped_error_lines = wrap_utf8_text_by_character_limit(
                        error_text,
                        maximum_characters_per_line
                    );

                    html_stream << "    <g>\n"
                                << "      <defs>\n"
                                << "        <clipPath id=\"" << clip_identifier << "\">\n"
                                << "          <rect x=\"" << format_float(image.coordinate_x)
                                << "\" y=\"" << format_float(svg_y)
                                << "\" width=\"" << format_float(image.width_in_points)
                                << "\" height=\"" << format_float(image.height_in_points)
                                << "\" />\n"
                                << "        </clipPath>\n"
                                << "      </defs>\n"
                                << "      <rect x=\"" << format_float(image.coordinate_x)
                                << "\" y=\"" << format_float(svg_y)
                                << "\" width=\"" << format_float(image.width_in_points)
                                << "\" height=\"" << format_float(image.height_in_points)
                                << "\" fill=\"rgba(220, 38, 38, 0.08)\" stroke=\"#dc2626\" stroke-width=\"1.2\" stroke-dasharray=\"5,3\" />\n"
                                << "      <g clip-path=\"url(#" << clip_identifier << ")\">\n"
                                << "        <text x=\"" << format_float(image.coordinate_x + 4.0f)
                                << "\" y=\"" << format_float(svg_y + 12.0f)
                                << "\" font-size=\"8\" fill=\"#b91c1c\">";
                    for (std::size_t line_index = 0; line_index < wrapped_error_lines.size(); ++line_index) {
                        if (line_index > 0) {
                            html_stream << "<tspan x=\"" << format_float(image.coordinate_x + 4.0f)
                                        << "\" dy=\"10.00\">"
                                        << escape_xml_and_html(wrapped_error_lines[line_index])
                                        << "</tspan>";
                        } else {
                            html_stream << escape_xml_and_html(wrapped_error_lines[line_index]);
                        }
                    }
                    html_stream << "</text>\n"
                                << "      </g>\n"
                                << "      <title>" << escape_xml_and_html(error_text) << "</title>\n"
                                << "    </g>\n";
                }
            }

            // 4. line_blocks
            for (const CoreLogic::OutputLine& line : page.line_blocks) {
                const float svg_start_y = page_height - line.start_coordinate_y;
                const float svg_end_y = page_height - line.end_coordinate_y;
                html_stream << "    <line x1=\"" << format_float(line.start_coordinate_x)
                            << "\" y1=\"" << format_float(svg_start_y)
                            << "\" x2=\"" << format_float(line.end_coordinate_x)
                            << "\" y2=\"" << format_float(svg_end_y)
                            << "\" stroke=\"#000000\" stroke-width=\"" << format_float(line.line_thickness)
                            << "\" stroke-linecap=\"square\" />\n";
            }

            // 5. text_blocks (chỉ vẽ chữ khi is_layout_valid == true)
            for (const CoreLogic::OutputTextBlock& text_block : page.text_blocks) {
                if (!text_block.is_layout_valid) {
                    continue;
                }
                const float svg_baseline_y = page_height - text_block.coordinate_y;
                const std::string fill_color = normalize_css_color(text_block.text_color, "#000000");

                std::string resolved_css_font = "'" + escape_xml_and_html(text_block.font_family) + "', sans-serif";
                if (!text_block.font_file_path.empty()) {
                    const FontFaceKey key { text_block.font_file_path, text_block.is_bold, text_block.is_italic };
                    const auto face_iterator = registered_font_faces.find(key);
                    if (face_iterator != registered_font_faces.end()) {
                        resolved_css_font = "'" + escape_xml_and_html(face_iterator->second) + "', '" +
                                            escape_xml_and_html(text_block.font_family) + "', sans-serif";
                    }
                }

                std::string text_decoration;
                if (text_block.is_underline && text_block.is_strikethrough) {
                    text_decoration = "underline line-through";
                } else if (text_block.is_underline) {
                    text_decoration = "underline";
                } else if (text_block.is_strikethrough) {
                    text_decoration = "line-through";
                }

                html_stream << "    <text xml:space=\"preserve\" x=\"" << format_float(text_block.coordinate_x)
                            << "\" y=\"" << format_float(svg_baseline_y)
                            << "\" font-family=\"" << resolved_css_font
                            << "\" font-size=\"" << format_float(text_block.font_size)
                            << "\" font-weight=\"" << (text_block.is_bold ? "bold" : "normal")
                            << "\" font-style=\"" << (text_block.is_italic ? "italic" : "normal")
                            << "\" fill=\"" << escape_xml_and_html(fill_color) << "\"";

                if (!text_decoration.empty()) {
                    html_stream << " text-decoration=\"" << text_decoration << "\"";
                }
                if (std::fabs(text_block.character_spacing_in_points) > 0.001f) {
                    html_stream << " letter-spacing=\"" << format_float(text_block.character_spacing_in_points) << "\"";
                }

                html_stream << ">" << escape_xml_and_html(text_block.text_content) << "</text>\n";
            }

            // 6. Lớp Debug Overlay (có thể bật/tắt)
            html_stream << "    <g class=\"debug-overlay-layer\">\n";

            // 6a. Khung lề nội dung theo PageSetup của section tương ứng
            const CoreLogic::PageSetup* page_setup =
                resolve_matching_page_setup(scenario.section_page_setups, page);
            if (page_setup != nullptr) {
                const float margin_left = page_setup->margin_left_in_points;
                const float margin_top = page_setup->margin_top_in_points;
                const float content_width =
                    page_setup->page_width_in_points -
                    page_setup->margin_left_in_points -
                    page_setup->margin_right_in_points -
                    page_setup->gutter_in_points;
                const float content_height =
                    page_setup->page_height_in_points -
                    page_setup->margin_top_in_points -
                    page_setup->margin_bottom_in_points;
                if (content_width > 0.0f && content_height > 0.0f) {
                    html_stream << "      <rect x=\"" << format_float(margin_left)
                                << "\" y=\"" << format_float(margin_top)
                                << "\" width=\"" << format_float(content_width)
                                << "\" height=\"" << format_float(content_height)
                                << "\" fill=\"none\" stroke=\"#2563eb\" stroke-width=\"0.9\" stroke-dasharray=\"6,4\" />\n";
                }
            }

            // 6b. Hộp bao từng OutputTextBlock + vạch baseline + nhãn xuất xứ + khung lỗi Fail-Visible
            bool labeled_header_band = false;
            bool labeled_footer_band = false;

            for (const CoreLogic::OutputTextBlock& text_block : page.text_blocks) {
                const float svg_baseline_y = page_height - text_block.coordinate_y;
                const float safe_font_size = (text_block.font_size > 0.0f) ? text_block.font_size : 10.0f;
                const float box_height = (text_block.layout_height_in_points > 0.0f)
                    ? text_block.layout_height_in_points
                    : (safe_font_size * 1.25f);
                const float estimated_ascent = std::min(box_height, safe_font_size * 0.90f);
                const float box_top_y = std::max(0.0f, svg_baseline_y - estimated_ascent);
                const std::string color = origin_overlay_color(text_block.block_origin);

                if (text_block.is_layout_valid) {
                    html_stream << "      <g>\n"
                                << "        <rect x=\"" << format_float(text_block.coordinate_x)
                                << "\" y=\"" << format_float(box_top_y)
                                << "\" width=\"" << format_float(text_block.layout_width_in_points)
                                << "\" height=\"" << format_float(box_height)
                                << "\" fill=\"none\" stroke=\"" << color << "\" stroke-width=\"0.4\" stroke-opacity=\"0.65\" />\n"
                                << "        <line x1=\"" << format_float(text_block.coordinate_x)
                                << "\" y1=\"" << format_float(svg_baseline_y)
                                << "\" x2=\"" << format_float(text_block.coordinate_x + text_block.layout_width_in_points)
                                << "\" y2=\"" << format_float(svg_baseline_y)
                                << "\" stroke=\"" << color << "\" stroke-width=\"0.4\" stroke-opacity=\"0.75\" />\n"
                                << "        <title>[" << origin_label(text_block.block_origin) << "] "
                                << escape_xml_and_html(text_block.text_content)
                                << " | Font: " << escape_xml_and_html(text_block.font_family)
                                << " (" << format_float(text_block.font_size) << "pt)</title>\n"
                                << "      </g>\n";
                } else {
                    html_stream << "      <g>\n"
                                << "        <rect x=\"" << format_float(text_block.coordinate_x)
                                << "\" y=\"" << format_float(box_top_y)
                                << "\" width=\"" << format_float(text_block.layout_width_in_points)
                                << "\" height=\"" << format_float(box_height)
                                << "\" fill=\"rgba(220, 38, 38, 0.14)\" stroke=\"#dc2626\" stroke-width=\"1.1\" stroke-dasharray=\"4,2\" />\n"
                                << "        <line x1=\"" << format_float(text_block.coordinate_x)
                                << "\" y1=\"" << format_float(svg_baseline_y)
                                << "\" x2=\"" << format_float(text_block.coordinate_x + text_block.layout_width_in_points)
                                << "\" y2=\"" << format_float(svg_baseline_y)
                                << "\" stroke=\"#dc2626\" stroke-width=\"0.6\" />\n"
                                << "        <title>[INVALID TEXT - " << origin_label(text_block.block_origin) << "] "
                                << escape_xml_and_html(text_block.diagnostic_error_message) << "</title>\n"
                                << "      </g>\n";
                }

                if (text_block.block_origin == CoreLogic::ContentBlockOrigin::HeaderBand && !labeled_header_band) {
                    labeled_header_band = true;
                    html_stream << "      <rect x=\"4\" y=\"" << format_float(std::max(2.0f, box_top_y))
                                << "\" width=\"46\" height=\"12\" rx=\"2\" fill=\"#7c3aed\" />\n"
                                << "      <text x=\"7\" y=\"" << format_float(std::max(11.0f, box_top_y + 9.0f))
                                << "\" font-size=\"8\" fill=\"#ffffff\" font-weight=\"bold\">HEADER</text>\n";
                } else if (text_block.block_origin == CoreLogic::ContentBlockOrigin::FooterBand && !labeled_footer_band) {
                    labeled_footer_band = true;
                    html_stream << "      <rect x=\"4\" y=\"" << format_float(std::max(2.0f, box_top_y))
                                << "\" width=\"46\" height=\"12\" rx=\"2\" fill=\"#d97706\" />\n"
                                << "      <text x=\"7\" y=\"" << format_float(std::max(11.0f, box_top_y + 9.0f))
                                << "\" font-size=\"8\" fill=\"#ffffff\" font-weight=\"bold\">FOOTER</text>\n";
                }
            }

            html_stream << "    </g>\n"
                        << "  </svg>\n"
                        << "</div>\n";
        }

        html_stream << "</div>\n";

        // Bảng kiểm định bất biến hình học
        html_stream << "<div class=\"panel\">\n"
                    << "  <h2>Kết quả Kiểm định Bất biến Hình học ("
                    << (geometry_report.passed ? "ĐẠT" : "VI PHẠM") << ")</h2>\n";
        if (geometry_report.violations.empty()) {
            html_stream << "  <p>Không phát hiện vi phạm hình học nào (0 NaN/Inf, kích thước trang và phần tử hợp lệ).</p>\n";
        } else {
            html_stream << "  <table class=\"diag-table\">\n"
                        << "    <thead><tr><th>Trang</th><th>Loại phần tử</th><th>Chỉ số</th><th>Chi tiết vi phạm</th></tr></thead>\n<tbody>\n";
            for (const GeometryInvariantViolation& violation : geometry_report.violations) {
                html_stream << "    <tr><td>" << violation.page_index
                            << "</td><td>" << escape_xml_and_html(violation.element_type)
                            << "</td><td>" << violation.element_index
                            << "</td><td class=\"sev-error\">" << escape_xml_and_html(violation.violation_message)
                            << "</td></tr>\n";
            }
            html_stream << "  </tbody></table>\n";
        }
        html_stream << "</div>\n";

        // Bảng chẩn đoán từ Core
        html_stream << "<div class=\"panel\">\n"
                    << "  <h2>Bảng Chẩn đoán từ Core (Diagnostic Records: "
                    << document_output.diagnostic_records.size() << ")</h2>\n";
        if (document_output.diagnostic_records.empty()) {
            html_stream << "  <p>Không có cảnh báo hoặc lỗi nào.</p>\n";
        } else {
            html_stream << "  <table class=\"diag-table\">\n"
                        << "    <thead><tr><th>Cấp độ</th><th>Thành phần</th><th>Trang</th><th>Tọa độ (X, Y)</th><th>Thông điệp</th></tr></thead>\n<tbody>\n";
            for (const CoreLogic::LayoutDiagnosticRecord& record : document_output.diagnostic_records) {
                html_stream << "    <tr><td class=\"" << severity_css_class(record.severity_level) << "\">"
                            << severity_level_to_string(record.severity_level)
                            << "</td><td>" << escape_xml_and_html(record.component_name)
                            << "</td><td>" << record.page_index
                            << "</td><td>(" << format_float(record.coordinate_x) << ", " << format_float(record.coordinate_y) << ")"
                            << "</td><td>" << escape_xml_and_html(record.error_message)
                            << "</td></tr>\n";
            }
            html_stream << "  </tbody></table>\n";
        }
        html_stream << "</div>\n";

        html_stream << R"JS(
<script>
(function() {
  var checkbox = document.getElementById('toggle-debug-overlay');
  if (checkbox) {
    checkbox.addEventListener('change', function() {
      if (checkbox.checked) {
        document.body.classList.remove('debug-overlay-hidden');
      } else {
        document.body.classList.add('debug-overlay-hidden');
      }
    });
  }
})();
</script>
</body>
</html>
)JS";

        if (output_html_path.has_parent_path()) {
            std::filesystem::create_directories(output_html_path.parent_path());
        }
        std::ofstream html_file_stream(output_html_path, std::ios::out | std::ios::trunc);
        if (!html_file_stream.is_open()) {
            return false;
        }
        html_file_stream << html_stream.str();
        html_file_stream.flush();
        return html_file_stream.good();
    }

    bool SvgVisualReportWriter::write_index_html_report(
        const std::vector<ScenarioReportSummary>& summaries,
        const std::filesystem::path& output_index_path
    ) const {
        std::ostringstream html_stream;
        html_stream.imbue(std::locale::classic());

        std::size_t passed_count = 0;
        for (const ScenarioReportSummary& summary : summaries) {
            if (summary.geometry_passed) {
                ++passed_count;
            }
        }

        html_stream << R"HTML(<!DOCTYPE html>
<html lang="vi">
<head>
<meta charset="UTF-8">
<title>CoreVisualHarness — Báo cáo Trực quan Cô lập</title>
<style>
body {
  margin: 0;
  padding: 32px;
  background: #f1f5f9;
  color: #0f172a;
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
}
.header-card {
  background: #0f172a;
  color: #f8fafc;
  padding: 20px 24px;
  border-radius: 12px;
  margin-bottom: 24px;
  display: flex;
  justify-content: space-between;
  align-items: center;
  flex-wrap: wrap;
  gap: 12px;
}
.header-card h1 { margin: 0 0 6px 0; font-size: 20px; }
.header-card p { margin: 0; color: #cbd5e1; font-size: 13px; }
.summary-pill {
  padding: 8px 16px;
  border-radius: 999px;
  font-weight: 700;
  font-size: 13px;
}
.pill-pass { background: #16a34a; color: #ffffff; }
.pill-fail { background: #dc2626; color: #ffffff; }
table.index-table {
  width: 100%;
  border-collapse: collapse;
  background: #ffffff;
  border-radius: 10px;
  overflow: hidden;
  box-shadow: 0 4px 14px rgba(15, 23, 42, 0.08);
  font-size: 14px;
}
table.index-table th, table.index-table td {
  padding: 12px 14px;
  text-align: left;
  border-bottom: 1px solid #e2e8f0;
  vertical-align: top;
}
table.index-table th {
  background: #f8fafc;
  color: #334155;
  font-size: 13px;
}
table.index-table a {
  color: #2563eb;
  font-weight: 600;
  text-decoration: none;
}
table.index-table a:hover { text-decoration: underline; }
.status-pass { color: #16a34a; font-weight: 700; }
.status-fail { color: #dc2626; font-weight: 700; }
</style>
</head>
<body>
)HTML";

        const bool all_passed = (passed_count == summaries.size());
        html_stream << "<div class=\"header-card\">\n"
                    << "  <div>\n"
                    << "    <h1>CoreVisualHarness — Báo cáo Trực quan 4 Pha Core</h1>\n"
                    << "    <p>Mock Reader + Mock SVG/HTML Writer trung thực tuyệt đối (không PoDoFo, không Reader/Writer thật).</p>\n"
                    << "  </div>\n"
                    << "  <div class=\"summary-pill " << (all_passed ? "pill-pass" : "pill-fail") << "\">"
                    << "Đạt " << passed_count << " / " << summaries.size() << " kịch bản"
                    << "</div>\n"
                    << "</div>\n";

        html_stream << "<table class=\"index-table\">\n"
                    << "  <thead>\n"
                    << "    <tr>\n"
                    << "      <th>Kịch bản</th>\n"
                    << "      <th>Mô tả</th>\n"
                    << "      <th>Số trang</th>\n"
                    << "      <th>Info</th>\n"
                    << "      <th>Warning</th>\n"
                    << "      <th>Error</th>\n"
                    << "      <th>Critical</th>\n"
                    << "      <th>Bất biến Hình học</th>\n"
                    << "    </tr>\n"
                    << "  </thead>\n"
                    << "  <tbody>\n";

        for (const ScenarioReportSummary& summary : summaries) {
            html_stream << "    <tr>\n"
                        << "      <td><a href=\"" << escape_xml_and_html(summary.html_file_name) << "\">"
                        << escape_xml_and_html(summary.scenario_title) << "</a></td>\n"
                        << "      <td>" << escape_xml_and_html(summary.scenario_description) << "</td>\n"
                        << "      <td>" << summary.page_count << "</td>\n"
                        << "      <td>" << summary.info_count << "</td>\n"
                        << "      <td>" << summary.warning_count << "</td>\n"
                        << "      <td>" << summary.error_count << "</td>\n"
                        << "      <td>" << summary.critical_count << "</td>\n"
                        << "      <td class=\"" << (summary.geometry_passed ? "status-pass" : "status-fail") << "\">"
                        << (summary.geometry_passed ? "PASS" : ("FAIL (" + std::to_string(summary.geometry_violation_count) + ")"))
                        << "</td>\n"
                        << "    </tr>\n";
        }

        html_stream << "  </tbody>\n</table>\n</body>\n</html>\n";

        if (output_index_path.has_parent_path()) {
            std::filesystem::create_directories(output_index_path.parent_path());
        }
        std::ofstream index_stream(output_index_path, std::ios::out | std::ios::trunc);
        if (!index_stream.is_open()) {
            return false;
        }
        index_stream << html_stream.str();
        index_stream.flush();
        return index_stream.good();
    }

} // namespace VisualHarness
