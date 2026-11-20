#include "writers/d2p/ContentStreamComposer.h"

#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/PdfObjectGraphBuilder.h"

#include <podofo/podofo.h>

#include <filesystem>
#include <exception>
#include <variant>

namespace DocumentWriters {
namespace {

void draw_text(PoDoFo::PdfPainter& painter,
               const RenderTextCommand& command,
               FontResourceResolver& fonts) {
    PoDoFo::PdfFont* resolved_font = fonts.resolve(command);
    if (resolved_font == nullptr) {
        return;
    }

    PoDoFo::PdfFont& font = *resolved_font;
    painter.TextState.SetFont(font, command.font_size);
    try {
        painter.DrawText(command.text, command.baseline.x, command.baseline.y);
    } catch (const PoDoFo::PdfError&) {
        return;
    } catch (const std::exception&) {
        return;
    }

    if (command.is_underline) {
        const PoDoFo::PdfTextState state { &font, command.font_size };
        const double underline_position = font.GetUnderlinePosition(state);
        painter.GraphicsState.SetLineWidth(font.GetUnderlineThickness(state));
        painter.DrawLine(command.baseline.x,
                         command.baseline.y + underline_position,
                         command.baseline.x + font.GetStringLength(command.text, state),
                         command.baseline.y + underline_position);
    }
}

} // namespace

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
                if (item.source_path.empty() ||
                    !std::filesystem::is_regular_file(item.source_path)) {
                    return;
                }

                try {
                    const PoDoFo::PdfImage& image = object_graph.load_image(item.source_path);
                    painter.DrawImage(image,
                                      item.lower_left.x,
                                      item.lower_left.y,
                                      item.width / image.GetWidth(),
                                      item.height / image.GetHeight());
                } catch (...) {
                    return;
                }
            } else {
                draw_text(painter, item, fonts);
            }
        }, command);
    }

    painter.FinishDrawing();
}

} // namespace DocumentWriters
