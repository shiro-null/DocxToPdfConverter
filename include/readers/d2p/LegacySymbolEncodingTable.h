#pragma once

#include <cstdint>
#include <string>

namespace DocumentReaders {
namespace internal {

enum class LegacySymbolFontFamily {
    None,
    Symbol,
    Wingdings,
    Wingdings2,
    Wingdings3,
    Webdings
};

struct LegacySymbolNormalizationResult {
    std::string normalized_utf8_text;
    bool did_remap_any_symbol = false;
};

LegacySymbolFontFamily identify_legacy_symbol_font_family(
    const std::string& raw_font_family_name
);

std::uint32_t map_legacy_symbol_code_point(
    LegacySymbolFontFamily font_family,
    std::uint32_t raw_code_point,
    bool allow_direct_single_byte_lookup
);

LegacySymbolNormalizationResult normalize_legacy_symbol_utf8_text(
    const std::string& input_utf8_text,
    const std::string& raw_font_family_name
);

} // namespace internal
} // namespace DocumentReaders