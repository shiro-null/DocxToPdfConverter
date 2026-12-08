#pragma once

#include "core/d2p/IFontMetricsProvider.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace CoreLogic {

    class FreeTypeHarfBuzzMetricsProvider final : public IFontMetricsProvider {
    private:
        struct CachedFontFaceEntry {
            std::vector<unsigned char> font_file_bytes;
            FT_Face freetype_face = nullptr;
            hb_font_t* harfbuzz_font = nullptr;
            FT_F26Dot6 last_configured_char_size_26_6 = -1;

            ~CachedFontFaceEntry();
        };

        FT_Library freetype_library_instance = nullptr;
        std::unordered_map<std::string, std::unique_ptr<CachedFontFaceEntry>> loaded_face_cache;
        std::mutex metrics_mutex;

        CachedFontFaceEntry* get_or_load_face_locked(
            const ResolvedFontFaceDescriptor& face_descriptor,
            std::string& output_error_message
        );

        bool configure_face_size_locked(
            CachedFontFaceEntry* face_entry,
            float font_size_in_points,
            std::string& output_error_message
        );

    public:
        FreeTypeHarfBuzzMetricsProvider();
        ~FreeTypeHarfBuzzMetricsProvider() override;

        FreeTypeHarfBuzzMetricsProvider(const FreeTypeHarfBuzzMetricsProvider&) = delete;
        FreeTypeHarfBuzzMetricsProvider& operator=(const FreeTypeHarfBuzzMetricsProvider&) = delete;

        bool is_font_available(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) override;

        FontResolutionResult resolve_font(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) override;

        bool does_primary_font_support_code_point(
            std::uint32_t unicode_code_point,
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) override;

        TextMeasurementResult measure_text_width_in_points(
            const std::string& text_content,
            const std::string& font_family_name,
            float font_size_in_points,
            bool is_bold,
            bool is_italic,
            float character_spacing_in_points,
            const std::string& language_tag,
            MissingFontPolicy missing_font_policy
        ) override;

        FontVerticalMetrics get_font_vertical_metrics(
            const std::string& font_family_name,
            float font_size_in_points,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) override;
    };

} // namespace CoreLogic
