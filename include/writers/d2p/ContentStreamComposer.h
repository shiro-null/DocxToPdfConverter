#pragma once

#include "RenderPlan.h"

namespace PoDoFo { class PdfPage; }

namespace DocumentWriters {

class FontResourceResolver;
class PdfObjectGraphBuilder;

class ContentStreamComposer {
public:
    void compose(const PageRenderPlan& plan,
                 PoDoFo::PdfPage& page,
                 FontResourceResolver& fonts,
                 PdfObjectGraphBuilder& object_graph) const;
};

} // namespace DocumentWriters
