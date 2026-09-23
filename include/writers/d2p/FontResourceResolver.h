#pragma once

#include "RenderPlan.h"

#include <filesystem>
#include <map>
#include <string>

namespace PoDoFo { class PdfFont; class PdfMemDocument; }

namespace DocumentWriters {

class WriterDiagnostics;

class FontResourceResolver {
public:
    FontResourceResolver(PoDoFo::PdfMemDocument& document, const WriterDiagnostics& diagnostics);

    PoDoFo::PdfFont& resolve(const RenderTextCommand& command);

private:
    struct FontKey {
        std::string font_family;
        bool bold = false;
        bool italic = false;

        bool operator<(const FontKey& other) const;
    };

    std::filesystem::path find_font_file(const FontKey& key) const;

    PoDoFo::PdfMemDocument& document;
    const WriterDiagnostics& diagnostics;
    std::map<FontKey, PoDoFo::PdfFont*> font_cache;
};

} // namespace DocumentWriters