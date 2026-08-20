#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace PoDoFo { class PdfImage; class PdfMemDocument; class PdfPage; }

namespace DocumentWriters {

class PdfObjectGraphBuilder {
public:
    PdfObjectGraphBuilder();
    ~PdfObjectGraphBuilder();

    PoDoFo::PdfMemDocument& document();
    PoDoFo::PdfPage& create_page(float width, float height);
    const PoDoFo::PdfImage& load_image(const std::string& source_path);

private:
    std::unique_ptr<PoDoFo::PdfMemDocument> pdf_document;
    std::unordered_map<std::string, std::unique_ptr<PoDoFo::PdfImage>> images;
};

} // namespace DocumentWriters
