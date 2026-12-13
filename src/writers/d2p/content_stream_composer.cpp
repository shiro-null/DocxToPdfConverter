#include "writers/d2p/ContentStreamComposer.h"

#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/PdfObjectGraphBuilder.h"
#include "writers/d2p/WriterDiagnostics.h"

#include <podofo/podofo.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <string>
#include <variant>

namespace DocumentWriters {
namespace {

constexpr double PI_CONSTANT = 3.14159265358979323846;

int parse_hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return 10 + (character - 'a');
    }
    if (character >= 'A' && character <= 'F') {
        return 10 + (character - 'A');
    }
    return -1;
}

bool parse_hex_rgb_color(const std::string& raw_color_string, PoDoFo::PdfColor& output_color) {
    if (raw_color_string.empty()) {
        return false;
    }

    std::string hex_digits = raw_color_string;
    if (hex_digits[0] == '#') {
        hex_digits.erase(0, 1);
    }
    if (hex_digits.size() != 6) {
        return false;
    }

    int nibbles[6] = { 0, 0, 0, 0, 0, 0 };
    for (std::size_t index = 0; index < 6; ++index) {
        nibbles[index] = parse_hex_digit(hex_digits[index]);
        if (nibbles[index] < 0) {
            return false;
        }
    }

    const double red_component = static_cast<double>((nibbles[0] << 4) | nibbles[1]) / 255.0;
    const double green_component = static_cast<double>((nibbles[2] << 4) | nibbles[3]) / 255.0;
    const double blue_component = static_cast<double>((nibbles[4] << 4) | nibbles[5]) / 255.0;
    output_color = PoDoFo::PdfColor(red_component, green_component, blue_component);
    return true;
}

std::string build_safe_diagnostic_preview(const std::string& source_text) {
    constexpr std::size_t MAXIMUM_PREVIEW_BYTES = 80;
    if (source_text.size() <= MAXIMUM_PREVIEW_BYTES) {
        return source_text;
    }

    std::size_t cut_length = MAXIMUM_PREVIEW_BYTES;
    while (cut_length > 0 &&
           (static_cast<unsigned char>(source_text[cut_length]) & 0xC0U) == 0x80U) {
        --cut_length;
    }
    return source_text.substr(0, cut_length) + "...";
}

void draw_rectangle(PoDoFo::PdfPainter& painter, const RenderRectangleCommand& command) {
    PoDoFo::PdfColor fill_color(0.0, 0.0, 0.0);
    if (!parse_hex_rgb_color(command.fill_color, fill_color)) {
        return;
    }

    painter.Save();
    painter.GraphicsState.SetNonStrokingColor(fill_color);
    painter.DrawRectangle(
        command.lower_left.x,
        command.lower_left.y,
        command.width,
        command.height,
        PoDoFo::PdfPathDrawMode::Fill
    );
    painter.Restore();
}

void draw_image(
    PoDoFo::PdfPainter& painter,
    const RenderImageCommand& command,
    PdfObjectGraphBuilder& object_graph,
    const WriterDiagnostics& diagnostics,
    std::size_t page_index,
    std::size_t command_index
) {
    const WriterDiagnosticContext diagnostic_context { page_index + 1, command_index + 1, "image" };
    if (command.source_path.empty()) {
        return;
    }
    const std::filesystem::path image_path = std::filesystem::u8path(command.source_path);
    if (!std::filesystem::is_regular_file(image_path)) {
        return;
    }

    try {
        const PoDoFo::PdfImage& image = object_graph.load_image(image_path.u8string());
        if (image.GetWidth() == 0 || image.GetHeight() == 0) {
            diagnostics.report(
                WriterDiagnosticLevel::Warning,
                "Image '" + command.source_path + "' has zero pixel dimensions; image skipped.",
                &diagnostic_context
            );
            return;
        }

        const double scale_x = static_cast<double>(command.width) / static_cast<double>(image.GetWidth());
        const double scale_y = static_cast<double>(command.height) / static_cast<double>(image.GetHeight());

        if (std::abs(command.rotation_degrees) > 0.01f) {
            const double center_x = static_cast<double>(command.lower_left.x) + (static_cast<double>(command.width) * 0.5);
            const double center_y = static_cast<double>(command.lower_left.y) + (static_cast<double>(command.height) * 0.5);
            // Trong hệ trục PDF hướng lên, xoay theo chiều kim đồng hồ tương ứng góc âm
            const double angle_in_radians = -static_cast<double>(command.rotation_degrees) * (PI_CONSTANT / 180.0);
            const double cosine_value = std::cos(angle_in_radians);
            const double sine_value = std::sin(angle_in_radians);

            const PoDoFo::Matrix rotation_around_center_matrix(
                cosine_value,
                sine_value,
                -sine_value,
                cosine_value,
                center_x,
                center_y
            );

            painter.Save();
            painter.GraphicsState.ConcatenateTransformationMatrix(rotation_around_center_matrix);
            painter.DrawImage(
                image,
                -static_cast<double>(command.width) * 0.5,
                -static_cast<double>(command.height) * 0.5,
                scale_x,
                scale_y
            );
            painter.Restore();
        } else {
            painter.DrawImage(
                image,
                command.lower_left.x,
                command.lower_left.y,
                scale_x,
                scale_y
            );
        }
    } catch (const PoDoFo::PdfError& pdf_error) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Failed to draw image '" + command.source_path + "': " + std::string(pdf_error.what()),
            &diagnostic_context
        );
    } catch (const std::exception& standard_error) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Failed to draw image '" + command.source_path + "': " + std::string(standard_error.what()),
            &diagnostic_context
        );
    } catch (...) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Failed to draw image '" + command.source_path + "' due to an unknown error.",
            &diagnostic_context
        );
    }
}

void draw_text(
    PoDoFo::PdfPainter& painter,
    const RenderTextCommand& command,
    FontResourceResolver& fonts,
    const WriterDiagnostics& diagnostics,
    std::size_t page_index,
    std::size_t command_index
) {
    const WriterDiagnosticContext diagnostic_context { page_index + 1, command_index + 1, "text" };
    PoDoFo::PdfFont* resolved_font = fonts.resolve(command);
    if (resolved_font == nullptr) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "No usable PDF font resolved for family '" + command.font_family +
                "' (file='" + command.font_file_path + "'); skipped text='" +
                build_safe_diagnostic_preview(command.text) + "'.",
            &diagnostic_context
        );
        return;
    }

    PoDoFo::PdfFont& font = *resolved_font;
    PoDoFo::PdfColor resolved_text_color(0.0, 0.0, 0.0);
    parse_hex_rgb_color(command.text_color, resolved_text_color);

    painter.Save();
    painter.GraphicsState.SetNonStrokingColor(resolved_text_color);
    painter.GraphicsState.SetStrokingColor(resolved_text_color);
    painter.TextState.SetFont(font, command.font_size);
    painter.TextState.SetCharSpacing(command.character_spacing_in_points);

    try {
        painter.DrawText(command.text, command.baseline.x, command.baseline.y);
    } catch (const PoDoFo::PdfError& pdf_error) {
        painter.Restore();
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "PoDoFo DrawText failed for font '" + command.font_family +
                "' (file='" + command.font_file_path + "'), text='" +
                build_safe_diagnostic_preview(command.text) + "': " + std::string(pdf_error.what()),
            &diagnostic_context
        );
        return;
    } catch (const std::exception& standard_error) {
        painter.Restore();
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "DrawText failed for font '" + command.font_family +
                "' (file='" + command.font_file_path + "'), text='" +
                build_safe_diagnostic_preview(command.text) + "': " + std::string(standard_error.what()),
            &diagnostic_context
        );
        return;
    }

    if (command.is_underline || command.is_strikethrough) {
        PoDoFo::PdfTextState text_state {};
        text_state.Font = &font;
        text_state.FontSize = command.font_size;
        text_state.CharSpacing = command.character_spacing_in_points;

        const double measured_width = (command.layout_width_in_points > 0.0f)
            ? static_cast<double>(command.layout_width_in_points)
            : font.GetStringLength(command.text, text_state);
        const double stroke_thickness = std::max(0.5, font.GetUnderlineThickness(text_state));
        painter.GraphicsState.SetLineWidth(stroke_thickness);

        if (command.is_underline) {
            const double underline_position = font.GetUnderlinePosition(text_state);
            painter.DrawLine(
                command.baseline.x,
                command.baseline.y + underline_position,
                command.baseline.x + measured_width,
                command.baseline.y + underline_position
            );
        }

        if (command.is_strikethrough) {
            const double strikethrough_y =
                static_cast<double>(command.baseline.y) + (0.30 * static_cast<double>(command.font_size));
            painter.DrawLine(
                command.baseline.x,
                strikethrough_y,
                command.baseline.x + measured_width,
                strikethrough_y
            );
        }
    }

    painter.Restore();
}

} // namespace

void ContentStreamComposer::compose(
    const PageRenderPlan& plan,
    PoDoFo::PdfPage& page,
    FontResourceResolver& fonts,
    PdfObjectGraphBuilder& object_graph,
    const WriterDiagnostics& diagnostics,
    std::size_t page_index
) const {
    PoDoFo::PdfPainter painter;
    painter.SetCanvas(page);

    const PoDoFo::PdfColor default_black_color(0.0, 0.0, 0.0);

    for (std::size_t command_index = 0; command_index < plan.commands.size(); ++command_index) {
        const RenderCommand& command = plan.commands[command_index];
        std::visit([&](const auto& item) {
            using CommandType = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<CommandType, RenderRectangleCommand>) {
                draw_rectangle(painter, item);
            } else if constexpr (std::is_same_v<CommandType, RenderImageCommand>) {
                draw_image(painter, item, object_graph, diagnostics, page_index, command_index);
            } else if constexpr (std::is_same_v<CommandType, RenderLineCommand>) {
                painter.Save();
                painter.GraphicsState.SetStrokingColor(default_black_color);
                painter.GraphicsState.SetLineWidth(item.thickness);
                painter.DrawLine(item.start.x, item.start.y, item.end.x, item.end.y);
                painter.Restore();
            } else {
                draw_text(painter, item, fonts, diagnostics, page_index, command_index);
            }
        }, command);
    }

    painter.FinishDrawing();
}

} // namespace DocumentWriters