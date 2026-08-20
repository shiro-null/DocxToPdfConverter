#include "writers/d2p/ContentStreamComposer.h"

#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/PdfObjectGraphBuilder.h"

#include <podofo/podofo.h>

#include <variant>

namespace DocumentWriters {
namespace {

void draw_text(PoDoFo::PdfPainter& painter,
               const RenderTextCommand& command,
               FontResourceResolver& fonts) {
    PoDoFo::PdfFont& font = fonts.resolve(command);
    painter.TextState.SetFont(font, command.font_size);
    painter.DrawText(command.text, command.baseline.x, command.baseline.y);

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
                const PoDoFo::PdfImage& image = object_graph.load_image(item.source_path);
                painter.DrawImage(image,
                                  item.lower_left.x,
                                  item.lower_left.y,
                                  item.width / image.GetWidth(),
                                  item.height / image.GetHeight());
            } else {
                draw_text(painter, item, fonts);
            }
        }, command);
    }

    painter.FinishDrawing();
}

} // namespace DocumentWriters
