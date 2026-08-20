#include "writers/d2p/PdfObjectGraphBuilder.h"

#include <podofo/podofo.h>

#include <stdexcept>

namespace DocumentWriters {

PdfObjectGraphBuilder::PdfObjectGraphBuilder()
    : pdf_document(std::make_unique<PoDoFo::PdfMemDocument>()) {
}

PdfObjectGraphBuilder::~PdfObjectGraphBuilder() = default;

PoDoFo::PdfMemDocument& PdfObjectGraphBuilder::document() {
    return *pdf_document;
}

PoDoFo::PdfPage& PdfObjectGraphBuilder::create_page(float width, float height) {
    return pdf_document->GetPages().CreatePage(PoDoFo::Rect(0.0, 0.0, width, height));
}

const PoDoFo::PdfImage& PdfObjectGraphBuilder::load_image(const std::string& source_path) {
    const auto existing = images.find(source_path);
    if (existing != images.end()) {
        return *existing->second;
    }

    std::unique_ptr<PoDoFo::PdfImage> image = pdf_document->CreateImage();
    image->Load(source_path);
    const auto inserted = images.emplace(source_path, std::move(image));
    return *inserted.first->second;
}

} // namespace DocumentWriters
