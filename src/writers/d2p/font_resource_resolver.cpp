#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/WriterDiagnostics.h"
#include <podofo/podofo.h>
#include <cstdlib>
#include <stdexcept>
#include <vector>
#include <filesystem>
#include <iostream>

namespace DocumentWriters {

namespace {
    std::filesystem::path find_operating_system_font_file_path(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        // Mặc định an toàn cho văn bản hành chính là Times New Roman
        std::string target_font_file_name = "times.ttf";

        if (font_family_name == "Times New Roman" || font_family_name == "Times") {
            if (is_bold == true && is_italic == true) {
                target_font_file_name = "timesbi.ttf";
            } else if (is_bold == true) {
                target_font_file_name = "timesbd.ttf";
            } else if (is_italic == true) {
                target_font_file_name = "timesi.ttf";
            } else {
                target_font_file_name = "times.ttf";
            }
        } else if (font_family_name == "Calibri") {
            if (is_bold == true && is_italic == true) {
                target_font_file_name = "calibriz.ttf";
            } else if (is_bold == true) {
                target_font_file_name = "calibrib.ttf";
            } else if (is_italic == true) {
                target_font_file_name = "calibrii.ttf";
            } else {
                target_font_file_name = "calibri.ttf";
            }
        } else if (font_family_name == "Tahoma") {
            if (is_bold == true) {
                target_font_file_name = "tahomabd.ttf";
            } else {
                target_font_file_name = "tahoma.ttf";
            }
        } else if (font_family_name == "Courier New" || font_family_name == "Courier") {
            if (is_bold == true && is_italic == true) {
                target_font_file_name = "courbi.ttf";
            } else if (is_bold == true) {
                target_font_file_name = "courbd.ttf";
            } else if (is_italic == true) {
                target_font_file_name = "couri.ttf";
            } else {
                target_font_file_name = "cour.ttf";
            }
        } else if (font_family_name == "Arial") {
            if (is_bold == true && is_italic == true) {
                target_font_file_name = "arialbi.ttf";
            } else if (is_bold == true) {
                target_font_file_name = "arialbd.ttf";
            } else if (is_italic == true) {
                target_font_file_name = "ariali.ttf";
            } else {
                target_font_file_name = "arial.ttf";
            }
        } else {
            // Trường hợp tên phông lạ hoặc Helvetica, ưu tiên Times New Roman để chữ không bị nở to
            if (is_bold == true && is_italic == true) {
                target_font_file_name = "timesbi.ttf";
            } else if (is_bold == true) {
                target_font_file_name = "timesbd.ttf";
            } else if (is_italic == true) {
                target_font_file_name = "timesi.ttf";
            } else {
                target_font_file_name = "times.ttf";
            }
        }

        #ifdef _WIN32
        const char* windows_directory_environment_variable = std::getenv("WINDIR");
        if (windows_directory_environment_variable != nullptr) {
            std::filesystem::path font_directory_path = std::filesystem::path(windows_directory_environment_variable) / "Fonts";
            std::filesystem::path full_font_file_path = font_directory_path / target_font_file_name;
            if (std::filesystem::exists(full_font_file_path) == true) {
                return full_font_file_path;
            }
            std::filesystem::path fallback_font_file_path = font_directory_path / "times.ttf";
            if (std::filesystem::exists(fallback_font_file_path) == true) {
                return fallback_font_file_path;
            }
        }
        #endif

        return {};
    }
} // anonymous namespace

FontResourceResolver::FontResourceResolver(PoDoFo::PdfMemDocument& document,
                                           const WriterDiagnostics& diagnostics)
    : document(document), diagnostics(diagnostics) {
}

bool FontResourceResolver::FontKey::operator<(const FontKey& other) const {
    if (font_family != other.font_family) {
        return font_family < other.font_family;
    }
    if (bold != other.bold) {
        return bold < other.bold;
    }
    return italic < other.italic;
}

std::filesystem::path FontResourceResolver::find_font_file(const FontKey& key) const {
    return find_operating_system_font_file_path(key.font_family, key.bold, key.italic);
}

PoDoFo::PdfFont& FontResourceResolver::resolve(const RenderTextCommand& command) {
    std::string font_family_to_resolve = command.font_family;
    if (font_family_to_resolve.empty() == true || font_family_to_resolve == "Helvetica") {
        font_family_to_resolve = "Times New Roman";
    }

    const FontKey key { font_family_to_resolve, command.is_bold, command.is_italic };
    const auto cached_font_iterator = font_cache.find(key);
    
    if (cached_font_iterator != font_cache.end()) {
        return *cached_font_iterator->second;
    }

    // 1. Ưu tiên kiểm tra xem command có mang đường dẫn file trực tiếp từ Core hay không
    std::filesystem::path operating_system_font_path;
    if (command.font_file_path.empty() == false && std::filesystem::exists(command.font_file_path) == true) {
        operating_system_font_path = command.font_file_path;
    } else {
        operating_system_font_path = find_font_file(key);
    }
    
    if (operating_system_font_path.empty() == true) {
        throw std::runtime_error("Khong tim thay phông chữ chuẩn trên hệ điều hành hiện tại.");
    }

    PoDoFo::PdfFontCreateParams creation_parameters;

    PoDoFo::PdfFont& initialized_font_reference = document.GetFonts().GetOrCreateFont(
        operating_system_font_path.string(),
        creation_parameters
    );
    
    font_cache.emplace(key, &initialized_font_reference);
    
    return initialized_font_reference;
}

} // namespace DocumentWriters