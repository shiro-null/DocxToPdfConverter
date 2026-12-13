#include "writers/d2p/FontResourceResolver.h"

#include "writers/d2p/WriterDiagnostics.h"

#include <podofo/podofo.h>

#include <cstdlib>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace DocumentWriters {
namespace {

std::string bundled_font_file_name(bool bold, bool italic) {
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

FontResourceResolver::FontResourceResolver(
    PoDoFo::PdfMemDocument& document,
    const WriterDiagnostics& diagnostics
)
    : document(document), diagnostics(diagnostics) {
}

bool FontResourceResolver::FontKey::operator<(const FontKey& other) const {
    if (bold != other.bold) {
        return bold < other.bold;
    }
    return italic < other.italic;
}

std::filesystem::path FontResourceResolver::find_font_file(const FontKey& key) const {
    const std::string file_name = bundled_font_file_name(key.bold, key.italic);
    const std::string regular_file_name = bundled_font_file_name(false, false);
    std::vector<std::filesystem::path> candidate_directories;

    if (const char* configured_directory = std::getenv("DOCX_PDF_FONT_DIR")) {
        candidate_directories.emplace_back(configured_directory);
    }
    candidate_directories.emplace_back(std::filesystem::current_path() / "assets" / "fonts");
    candidate_directories.emplace_back(std::filesystem::current_path().parent_path() / "assets" / "fonts");
    candidate_directories.emplace_back(std::filesystem::current_path().parent_path().parent_path() / "assets" / "fonts");

    for (const std::filesystem::path& directory : candidate_directories) {
        const std::filesystem::path candidate_path = directory / file_name;
        if (std::filesystem::is_regular_file(candidate_path)) {
            return candidate_path;
        }
    }

    for (const std::filesystem::path& directory : candidate_directories) {
        const std::filesystem::path regular_candidate_path = directory / regular_file_name;
        if (std::filesystem::is_regular_file(regular_candidate_path)) {
            diagnostics.report(
                WriterDiagnosticLevel::Warning,
                "Requested Noto Sans style was not found; using the regular bundled font."
            );
            return regular_candidate_path;
        }
    }
    return {};
}

PoDoFo::PdfFont* FontResourceResolver::resolve_from_exact_file_path(
    const std::string& requested_font_file_path
) {
    if (requested_font_file_path.empty()) {
        return nullptr;
    }

    const auto cached_iterator = exact_path_font_cache.find(requested_font_file_path);
    if (cached_iterator != exact_path_font_cache.end()) {
        return cached_iterator->second;
    }

    if (failed_font_file_paths.count(requested_font_file_path) > 0) {
        return nullptr;
    }

    std::error_code filesystem_error;
    const std::filesystem::path font_path = std::filesystem::u8path(requested_font_file_path);
    if (!std::filesystem::is_regular_file(font_path, filesystem_error)) {
        failed_font_file_paths.insert(requested_font_file_path);
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Core-resolved font file was not found: '" + requested_font_file_path + "'; falling back to bundled font."
        );
        return nullptr;
    }

    try {
        PoDoFo::PdfFont& loaded_font = document.GetFonts().GetOrCreateFont(font_path.u8string());
        exact_path_font_cache.emplace(requested_font_file_path, &loaded_font);
        return &loaded_font;
    } catch (const PoDoFo::PdfError& error) {
        failed_font_file_paths.insert(requested_font_file_path);
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Core-resolved font file '" + requested_font_file_path +
                "' could not be loaded by PoDoFo (" + std::string(error.what()) + "); falling back to bundled font."
        );
        return nullptr;
    } catch (const std::exception& error) {
        failed_font_file_paths.insert(requested_font_file_path);
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Core-resolved font file '" + requested_font_file_path +
                "' could not be loaded by PoDoFo (" + std::string(error.what()) + "); falling back to bundled font."
        );
        return nullptr;
    }
}

PoDoFo::PdfFont* FontResourceResolver::resolve(const RenderTextCommand& command) {
    if (!command.font_file_path.empty()) {
        if (PoDoFo::PdfFont* exact_font = resolve_from_exact_file_path(command.font_file_path)) {
            return exact_font;
        }
    }

    const FontKey key { command.is_bold, command.is_italic };
    const auto cached_iterator = font_cache.find(key);
    if (cached_iterator != font_cache.end()) {
        return cached_iterator->second;
    }

    const std::filesystem::path fallback_font_path = find_font_file(key);
    if (fallback_font_path.empty()) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Bundled Noto Sans font was not found; text in this run will be skipped."
        );
        return nullptr;
    }

    if (!command.font_family.empty() && command.font_family != "Noto Sans") {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Font family '" + command.font_family + "' is mapped to bundled Noto Sans."
        );
    }

    try {
        PoDoFo::PdfFont& fallback_font = document.GetFonts().GetOrCreateFont(fallback_font_path.u8string());
        font_cache.emplace(key, &fallback_font);
        return &fallback_font;
    } catch (const PoDoFo::PdfError& error) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Bundled font could not be loaded: " + std::string(error.what())
        );
        return nullptr;
    } catch (const std::exception& error) {
        diagnostics.report(
            WriterDiagnosticLevel::Warning,
            "Bundled font could not be loaded: " + std::string(error.what())
        );
        return nullptr;
    }
}

} // namespace DocumentWriters