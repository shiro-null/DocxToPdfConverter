#pragma once

#include "RenderPlan.h"

#include <cstddef>

namespace PoDoFo { class PdfPage; }

namespace DocumentWriters {

class FontResourceResolver;
class PdfObjectGraphBuilder;
class WriterDiagnostics;

class ContentStreamComposer {
public:
    void compose(
        const PageRenderPlan& plan,
        PoDoFo::PdfPage& page,
        FontResourceResolver& fonts,
        PdfObjectGraphBuilder& object_graph,
        const WriterDiagnostics& diagnostics,
        std::size_t page_index
    ) const;
};

} // namespace DocumentWriters