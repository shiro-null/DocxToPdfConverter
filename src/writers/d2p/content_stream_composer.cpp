#include "writers/d2p/ContentStreamComposer.h"
#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/PdfObjectGraphBuilder.h"
#include "core/d2p/DiagnosticLog.h"

#include <podofo/podofo.h>
#include <variant>
#include <string>
#include <iostream>
#include <algorithm>

namespace DocumentWriters {
namespace {

PoDoFo::PdfColor parse_hex_color(const std::string& color) {
    if (color.size() != 6) {
        return PoDoFo::PdfColor(1.0, 1.0, 1.0);
    }
    try {
        const unsigned long value = std::stoul(color, nullptr, 16);
        return PoDoFo::PdfColor(
            static_cast<double>((value >> 16) & 0xFF) / 255.0,
            static_cast<double>((value >> 8) & 0xFF) / 255.0,
            static_cast<double>(value & 0xFF) / 255.0);
    } catch (const std::exception&) {
        return PoDoFo::PdfColor(1.0, 1.0, 1.0);
    }
}

void draw_rectangle(PoDoFo::PdfPainter& painter, const RenderRectangleCommand& command) {
    painter.GraphicsState.SetNonStrokingColor(parse_hex_color(command.fill_color));
    painter.DrawRectangle(command.lower_left.x,
                          command.lower_left.y,
                          command.width,
                          command.height,
                          PoDoFo::PdfPathDrawMode::Fill);
}

// Hàm hỗ trợ giải mã và làm sạch chuỗi ký tự UTF-8, loại bỏ các ký tự điều khiển gây sập bộ mã hóa CID
std::string sanitize_utf8_text_for_font_rendering(const std::string& input_text_content, const PoDoFo::PdfFont& target_font) {
    if (input_text_content.empty() == true) {
        return {};
    }

    std::string sanitized_output_string;
    sanitized_output_string.reserve(input_text_content.size());

    std::size_t current_byte_index = 0;
    const std::size_t total_string_byte_length = input_text_content.length();

    while (current_byte_index < total_string_byte_length) {
        const unsigned char current_lead_byte = static_cast<unsigned char>(input_text_content[current_byte_index]);
        char32_t current_unicode_code_point = 0;
        std::size_t current_character_sequence_length = 0;

        if (current_lead_byte < 0x80) {
            current_unicode_code_point = current_lead_byte;
            current_character_sequence_length = 1;
        } else if ((current_lead_byte & 0xE0) == 0xC0) {
            if (current_byte_index + 1 < total_string_byte_length) {
                current_unicode_code_point = ((current_lead_byte & 0x1F) << 6) |
                                             (static_cast<unsigned char>(input_text_content[current_byte_index + 1]) & 0x3F);
                current_character_sequence_length = 2;
            }
        } else if ((current_lead_byte & 0xF0) == 0xE0) {
            if (current_byte_index + 2 < total_string_byte_length) {
                current_unicode_code_point = ((current_lead_byte & 0x0F) << 12) |
                                             ((static_cast<unsigned char>(input_text_content[current_byte_index + 1]) & 0x3F) << 6) |
                                             (static_cast<unsigned char>(input_text_content[current_byte_index + 2]) & 0x3F);
                current_character_sequence_length = 3;
            }
        } else if ((current_lead_byte & 0xF8) == 0xF0) {
            if (current_byte_index + 3 < total_string_byte_length) {
                current_unicode_code_point = ((current_lead_byte & 0x07) << 18) |
                                             ((static_cast<unsigned char>(input_text_content[current_byte_index + 1]) & 0x3F) << 12) |
                                             ((static_cast<unsigned char>(input_text_content[current_byte_index + 2]) & 0x3F) << 6) |
                                             (static_cast<unsigned char>(input_text_content[current_byte_index + 3]) & 0x3F);
                current_character_sequence_length = 4;
            }
        }

        if (current_character_sequence_length == 0) {
            current_byte_index = current_byte_index + 1;
            continue;
        }

        // Bỏ qua các ký tự điều khiển xuống dòng gây lỗi cho PoDoFo
        if (current_unicode_code_point == U'\r' || current_unicode_code_point == U'\n' || current_unicode_code_point == 0) {
            current_byte_index = current_byte_index + current_character_sequence_length;
            continue;
        }

        // Chuyển ký tự tab thành khoảng trắng thông thường
        if (current_unicode_code_point == U'\t') {
            sanitized_output_string.push_back(' ');
            current_byte_index = current_byte_index + current_character_sequence_length;
            continue;
        }

        // Chuyển đổi các dấu chấm đầu dòng đặc thù của Microsoft Word về khoảng trắng hoặc ký tự an toàn
        if (current_unicode_code_point >= 0xF000 && current_unicode_code_point <= 0xF0FF) {
            sanitized_output_string.push_back(' ');
            current_byte_index = current_byte_index + current_character_sequence_length;
            continue;
        }

        // Kiểm tra xem phông chữ có hỗ trợ ký tự Unicode này hay không
        unsigned target_glyph_index = 0;
        const bool has_valid_glyph = target_font.TryGetGID(current_unicode_code_point, PoDoFo::PdfGlyphAccess::FontProgram, target_glyph_index);

        if (has_valid_glyph == true && target_glyph_index != 0) {
            sanitized_output_string.append(input_text_content, current_byte_index, current_character_sequence_length);
        } else if (current_unicode_code_point == 0x00A0) { // Khoảng trắng không ngắt dòng
            sanitized_output_string.push_back(' ');
        }

        current_byte_index = current_byte_index + current_character_sequence_length;
    }

    return sanitized_output_string;
}

void draw_text(PoDoFo::PdfPainter& painter,
               const RenderTextCommand& command,
               FontResourceResolver& fonts) {
    if (command.text.empty() == true) {
        return;
    }

    CoreLogic::DiagnosticLog::append(
        "PdfWriter",
        "event=text font_family=" + command.font_family
            + " font_size=" + std::to_string(command.font_size)
            + " bold=" + std::to_string(command.is_bold)
            + " sample=" + command.text.substr(0, std::min<std::size_t>(15, command.text.length())));

    PoDoFo::PdfFont& font = fonts.resolve(command);
    
    // Làm sạch chuỗi trước khi đưa cho PoDoFo vẽ để ngăn ngừa hoàn toàn lỗi CID encoding
    const std::string renderable_text_content = sanitize_utf8_text_for_font_rendering(command.text, font);
    if (renderable_text_content.empty() == true) {
        return;
    }

    painter.TextState.SetFont(font, command.font_size);
    painter.DrawText(renderable_text_content, command.baseline.x, command.baseline.y);

    if (command.is_underline == true) {
        const PoDoFo::PdfTextState state { &font, command.font_size };
        const double underline_position = font.GetUnderlinePosition(state);
        painter.GraphicsState.SetLineWidth(font.GetUnderlineThickness(state));
        painter.DrawLine(command.baseline.x,
                         command.baseline.y + underline_position,
                         command.baseline.x + font.GetStringLength(renderable_text_content, state),
                         command.baseline.y + underline_position);
    }
}

} // Kết thúc không gian tên ẩn danh

void ContentStreamComposer::compose(const PageRenderPlan& plan,
                                    PoDoFo::PdfPage& page,
                                    FontResourceResolver& fonts,
                                    PdfObjectGraphBuilder& object_graph) const {
    PoDoFo::PdfPainter painter;
    painter.SetCanvas(page);

    for (const RenderCommand& command : plan.commands) {
        std::visit([&](const auto& item) {
            using Command = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<Command, RenderLineCommand>) {
                painter.GraphicsState.SetLineWidth(item.thickness);
                painter.DrawLine(item.start.x, item.start.y, item.end.x, item.end.y);
            } else if constexpr (std::is_same_v<Command, RenderImageCommand>) {
                const PoDoFo::PdfImage& image = object_graph.load_image(item.source_path);
                painter.DrawImage(image,
                                  item.lower_left.x,
                                  item.lower_left.y,
                                  item.width / image.GetWidth(),
                                  item.height / image.GetHeight());
            } else if constexpr (std::is_same_v<Command, RenderRectangleCommand>) {
                draw_rectangle(painter, item);
            } else {
                draw_text(painter, item, fonts);
            }
        }, command);
    }

    painter.FinishDrawing();
}

} // namespace DocumentWriters