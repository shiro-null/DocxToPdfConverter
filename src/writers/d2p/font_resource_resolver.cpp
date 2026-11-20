#include "writers/d2p/FontResourceResolver.h"

#include "writers/d2p/WriterDiagnostics.h"

#include <podofo/podofo.h>

#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace DocumentWriters {
namespace {

std::string font_file_name(bool bold, bool italic) {
    if (bold && italic) {
        return "NotoSans-BoldItalic.ttf";
    }
    if (bold) {
        return "NotoSans-Bold.ttf";
    }
    if (italic) {
        return "NotoSans-Italic.ttf";
    }
    return "NotoSans-Regular.ttf";
}

} // namespace

FontResourceResolver::FontResourceResolver(PoDoFo::PdfMemDocument& document,
                                           const WriterDiagnostics& diagnostics)
    : document(document), diagnostics(diagnostics) {
}

bool FontResourceResolver::FontKey::operator<(const FontKey& other) const {
    if (bold != other.bold) {
        return bold < other.bold;
    }
    return italic < other.italic;
}

std::filesystem::path FontResourceResolver::find_font_file(const FontKey& key) const {
    const std::string file_name = font_file_name(key.bold, key.italic);
    const std::string regular_file_name = font_file_name(false, false);
    std::vector<std::filesystem::path> candidates;

    if (const char* configured_directory = std::getenv("DOCX_PDF_FONT_DIR")) {
        candidates.emplace_back(configured_directory);
    }
    candidates.emplace_back(std::filesystem::current_path() / "assets" / "fonts");
    candidates.emplace_back(std::filesystem::current_path().parent_path() / "assets" / "fonts");
    candidates.emplace_back(std::filesystem::current_path().parent_path().parent_path() / "assets" / "fonts");

    for (const auto& directory : candidates) {
        const auto candidate = directory / file_name;
        if (std::filesystem::is_regular_file(candidate)) {
            return candidate;
        }
    }

    for (const auto& directory : candidates) {
        const auto regular_candidate = directory / regular_file_name;
        if (std::filesystem::is_regular_file(regular_candidate)) {
            diagnostics.report(WriterDiagnosticLevel::Warning,
                               "Requested Noto Sans style was not found; using the regular bundled font.");
            return regular_candidate;
        }
    }
    return {};
}

PoDoFo::PdfFont* FontResourceResolver::resolve(const RenderTextCommand& command) {
    const FontKey key { command.is_bold, command.is_italic };
    const auto cached = font_cache.find(key);
    if (cached != font_cache.end()) {
        return cached->second;
    }

    const std::filesystem::path font_path = find_font_file(key);
    if (font_path.empty()) {
        diagnostics.report(WriterDiagnosticLevel::Warning,
                           "Bundled Noto Sans font was not found; text in this run will be skipped.");
        return nullptr;
    }

    if (!command.font_family.empty() && command.font_family != "Noto Sans") {
        diagnostics.report(WriterDiagnosticLevel::Warning,
                           "Font family '" + command.font_family + "' is mapped to bundled Noto Sans.");
    }

    try {
        PoDoFo::PdfFont& font = document.GetFonts().GetOrCreateFont(font_path.string());
        font_cache.emplace(key, &font);
        return &font;
    } catch (const PoDoFo::PdfError& error) {
        diagnostics.report(WriterDiagnosticLevel::Warning,
                           "Bundled font could not be loaded: " + std::string(error.what()));
        return nullptr;
    } catch (const std::exception& error) {
        diagnostics.report(WriterDiagnosticLevel::Warning,
                           "Bundled font could not be loaded: " + std::string(error.what()));
        return nullptr;
    }
}

} // namespace DocumentWriters
