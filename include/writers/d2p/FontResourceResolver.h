#pragma once

#include "RenderPlan.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace PoDoFo { class PdfFont; class PdfMemDocument; }

namespace DocumentWriters {

class WriterDiagnostics;

class FontResourceResolver {
public:
    FontResourceResolver(PoDoFo::PdfMemDocument& document, const WriterDiagnostics& diagnostics);

    PoDoFo::PdfFont* resolve(const RenderTextCommand& command);

private:
    struct FontKey {
        bool bold = false;
        bool italic = false;

        bool operator<(const FontKey& other) const;
    };

    std::filesystem::path find_font_file(const FontKey& key) const;
    PoDoFo::PdfFont* resolve_from_exact_file_path(const std::string& requested_font_file_path);

    PoDoFo::PdfMemDocument& document;
    const WriterDiagnostics& diagnostics;
    std::map<std::string, PoDoFo::PdfFont*> exact_path_font_cache;
    std::set<std::string> failed_font_file_paths;
    std::map<FontKey, PoDoFo::PdfFont*> font_cache;
};

} // namespace DocumentWriters