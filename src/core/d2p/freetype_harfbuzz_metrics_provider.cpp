#include "core/d2p/FreeTypeHarfBuzzMetricsProvider.h"
#include "core/d2p/LayoutLogger.h"

#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace CoreLogic {

    namespace {

        std::string build_face_cache_key(const ResolvedFontFaceDescriptor& face_descriptor) {
            return face_descriptor.font_file_path.string() + "#" + std::to_string(face_descriptor.face_index);
        }

        bool read_binary_file_into_buffer(
            const std::filesystem::path& file_path,
            std::vector<unsigned char>& output_buffer
        ) {
            std::ifstream input_stream(file_path, std::ios::binary | std::ios::ate);
            if (!input_stream.is_open()) {
                return false;
            }
            const std::streamsize file_size = input_stream.tellg();
            if (file_size <= 0) {
                return false;
            }
            input_stream.seekg(0, std::ios::beg);
            output_buffer.resize(static_cast<std::size_t>(file_size));
            if (!input_stream.read(reinterpret_cast<char*>(output_buffer.data()), file_size)) {
                output_buffer.clear();
                return false;
            }
            return true;
        }

        bool should_ignore_codepoint_for_glyph_coverage(char32_t codepoint) {
            if (codepoint <= 0x20U || codepoint == 0x00A0U || codepoint == 0x00ADU || codepoint == 0xFEFFU) {
                return true;
            }
            if (codepoint >= 0x200BU && codepoint <= 0x200FU) {
                return true;
            }
            return false;
        }

        std::vector<char32_t> extract_unique_visible_codepoints(const std::string& utf8_text) {
            std::vector<char32_t> unique_codepoints;
            std::size_t byte_index = 0;

            while (byte_index < utf8_text.size()) {
                const unsigned char lead_byte = static_cast<unsigned char>(utf8_text[byte_index]);
                char32_t decoded_codepoint = 0;
                std::size_t sequence_length = 1;

                if (lead_byte < 0x80U) {
                    decoded_codepoint = static_cast<char32_t>(lead_byte);
                    sequence_length = 1;
                } else if ((lead_byte & 0xE0U) == 0xC0U && byte_index + 1 < utf8_text.size()) {
                    decoded_codepoint =
                        (static_cast<char32_t>(lead_byte & 0x1FU) << 6) |
                        static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU);
                    sequence_length = 2;
                } else if ((lead_byte & 0xF0U) == 0xE0U && byte_index + 2 < utf8_text.size()) {
                    decoded_codepoint =
                        (static_cast<char32_t>(lead_byte & 0x0FU) << 12) |
                        (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU) << 6) |
                        static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 2]) & 0x3FU);
                    sequence_length = 3;
                } else if ((lead_byte & 0xF8U) == 0xF0U && byte_index + 3 < utf8_text.size()) {
                    decoded_codepoint =
                        (static_cast<char32_t>(lead_byte & 0x07U) << 18) |
                        (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU) << 12) |
                        (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 2]) & 0x3FU) << 6) |
                        static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 3]) & 0x3FU);
                    sequence_length = 4;
                } else {
                    byte_index += 1;
                    continue;
                }

                byte_index += sequence_length;
                if (should_ignore_codepoint_for_glyph_coverage(decoded_codepoint)) {
                    continue;
                }
                if (std::find(unique_codepoints.begin(), unique_codepoints.end(), decoded_codepoint) ==
                    unique_codepoints.end()) {
                    unique_codepoints.push_back(decoded_codepoint);
                }
            }

            return unique_codepoints;
        }

        std::size_t count_missing_glyphs_in_face(
            FT_Face inspected_face,
            const std::vector<char32_t>& required_codepoints
        ) {
            if (inspected_face == nullptr) {
                return required_codepoints.size();
            }
            std::size_t missing_glyph_count = 0;
            for (char32_t codepoint : required_codepoints) {
                if (FT_Get_Char_Index(inspected_face, static_cast<FT_ULong>(codepoint)) == 0U) {
                    ++missing_glyph_count;
                }
            }
            return missing_glyph_count;
        }

    } // namespace

    FreeTypeHarfBuzzMetricsProvider::CachedFontFaceEntry::~CachedFontFaceEntry() {
        if (harfbuzz_font != nullptr) {
            hb_font_destroy(harfbuzz_font);
            harfbuzz_font = nullptr;
        }
        if (freetype_face != nullptr) {
            FT_Done_Face(freetype_face);
            freetype_face = nullptr;
        }
        font_file_bytes.clear();
    }

    FreeTypeHarfBuzzMetricsProvider::FreeTypeHarfBuzzMetricsProvider() {
        const FT_Error init_error = FT_Init_FreeType(&freetype_library_instance);
        if (init_error != 0) {
            freetype_library_instance = nullptr;
            LayoutLogger::get_global_logger_instance().log_error(
                "FreeTypeHarfBuzzMetricsProvider",
                "Unable to initialize the FreeType library. Error code: " + std::to_string(init_error)
            );
        }
    }

    FreeTypeHarfBuzzMetricsProvider::~FreeTypeHarfBuzzMetricsProvider() {
        std::lock_guard<std::mutex> lock_guard_instance(metrics_mutex);
        loaded_face_cache.clear();
        if (freetype_library_instance != nullptr) {
            FT_Done_FreeType(freetype_library_instance);
            freetype_library_instance = nullptr;
        }
    }

    FreeTypeHarfBuzzMetricsProvider::CachedFontFaceEntry*
    FreeTypeHarfBuzzMetricsProvider::get_or_load_face_locked(
        const ResolvedFontFaceDescriptor& face_descriptor,
        std::string& output_error_message
    ) {
        if (freetype_library_instance == nullptr) {
            output_error_message = "The FreeType library has not been initialized.";
            return nullptr;
        }

        const std::string cache_key = build_face_cache_key(face_descriptor);
        const auto cache_iterator = loaded_face_cache.find(cache_key);
        if (cache_iterator != loaded_face_cache.end()) {
            return cache_iterator->second.get();
        }

        auto new_entry = std::make_unique<CachedFontFaceEntry>();
        if (!read_binary_file_into_buffer(face_descriptor.font_file_path, new_entry->font_file_bytes)) {
            output_error_message = "Unable to read font file: '" + face_descriptor.font_file_path.string() + "'.";
            return nullptr;
        }

        const FT_Error face_error = FT_New_Memory_Face(
            freetype_library_instance,
            new_entry->font_file_bytes.data(),
            static_cast<FT_Long>(new_entry->font_file_bytes.size()),
            face_descriptor.face_index,
            &new_entry->freetype_face
        );

        if (face_error != 0 || new_entry->freetype_face == nullptr) {
            output_error_message = "FT_New_Memory_Face failed for '" +
                                   face_descriptor.font_file_path.string() +
                                   "' (face_index=" + std::to_string(face_descriptor.face_index) +
                                   ", error code=" + std::to_string(face_error) + ").";
            return nullptr;
        }

        new_entry->harfbuzz_font = hb_ft_font_create_referenced(new_entry->freetype_face);
        if (new_entry->harfbuzz_font == nullptr) {
            output_error_message = "hb_ft_font_create_referenced failed for '" +
                                   face_descriptor.font_file_path.string() + "'.";
            return nullptr;
        }

        CachedFontFaceEntry* raw_entry_pointer = new_entry.get();
        loaded_face_cache.emplace(cache_key, std::move(new_entry));
        return raw_entry_pointer;
    }

    bool FreeTypeHarfBuzzMetricsProvider::configure_face_size_locked(
        CachedFontFaceEntry* face_entry,
        float font_size_in_points,
        std::string& output_error_message
    ) {
        if (face_entry == nullptr || face_entry->freetype_face == nullptr || face_entry->harfbuzz_font == nullptr) {
            output_error_message = "Invalid face entry while configuring the font size.";
            return false;
        }

        const FT_F26Dot6 target_char_size_26_6 =
            static_cast<FT_F26Dot6>(std::lround(font_size_in_points * 64.0f));
        if (target_char_size_26_6 <= 0) {
            output_error_message = "The converted 26.6 fixed-point font size is <= 0.";
            return false;
        }

        if (face_entry->last_configured_char_size_26_6 != target_char_size_26_6) {
            const FT_Error size_error = FT_Set_Char_Size(
                face_entry->freetype_face,
                0,
                target_char_size_26_6,
                72,
                72
            );
            if (size_error != 0) {
                output_error_message = "FT_Set_Char_Size failed (error code=" + std::to_string(size_error) + ").";
                return false;
            }
            face_entry->last_configured_char_size_26_6 = target_char_size_26_6;
            hb_ft_font_changed(face_entry->harfbuzz_font);
        }

        return true;
    }

    bool FreeTypeHarfBuzzMetricsProvider::is_font_available(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        MissingFontPolicy missing_font_policy
    ) {
        const FontResolutionResult result = resolve_font(
            font_family_name,
            is_bold,
            is_italic,
            missing_font_policy
        );
        return result.resolution_status != FontResolutionStatus::NotFound;
    }

    FontResolutionResult FreeTypeHarfBuzzMetricsProvider::resolve_font(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        MissingFontPolicy missing_font_policy
    ) {
        const bool allow_substitution = (missing_font_policy == MissingFontPolicy::SubstituteWithWarning);
        return FontCatalogResolver::get_global_font_catalog_resolver_instance().resolve_font_with_fallback(
            font_family_name,
            is_bold,
            is_italic,
            allow_substitution
        );
    }

    bool FreeTypeHarfBuzzMetricsProvider::does_primary_font_support_code_point(
        std::uint32_t unicode_code_point,
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        MissingFontPolicy missing_font_policy
    ) {
        (void)missing_font_policy;
        if (unicode_code_point <= 0x20U || unicode_code_point == 0x00A0U) {
            return true;
        }

        const FontResolutionResult resolution = resolve_font(
            font_family_name,
            is_bold,
            is_italic,
            MissingFontPolicy::ReserveBlankSpace
        );
        if (resolution.resolution_status == FontResolutionStatus::NotFound) {
            return false;
        }

        std::lock_guard<std::mutex> lock_guard_instance(metrics_mutex);
        std::string face_error_message;
        CachedFontFaceEntry* face_entry =
            get_or_load_face_locked(resolution.face_descriptor, face_error_message);
        if (face_entry == nullptr) {
            LayoutLogger::get_global_logger_instance().log_warning(
                "FreeTypeHarfBuzzMetricsProvider",
                "Unable to check glyph coverage for font '" + font_family_name + "': " + face_error_message
            );
            return false;
        }

        return FT_Get_Char_Index(
            face_entry->freetype_face,
            static_cast<FT_ULong>(unicode_code_point)
        ) != 0U;
    }

    TextMeasurementResult FreeTypeHarfBuzzMetricsProvider::measure_text_width_in_points(
        const std::string& text_content,
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic,
        float character_spacing_in_points,
        const std::string& language_tag,
        MissingFontPolicy missing_font_policy
    ) {
        TextMeasurementResult measurement_result;

        if (!std::isfinite(font_size_in_points) || font_size_in_points <= 0.0f) {
            measurement_result.is_valid = false;
            measurement_result.diagnostic_error_message =
                "Invalid font size (" + std::to_string(font_size_in_points) + " pt).";
            return measurement_result;
        }

        const FontResolutionResult resolution = resolve_font(
            font_family_name,
            is_bold,
            is_italic,
            missing_font_policy
        );
        measurement_result.resolution_status = resolution.resolution_status;
        measurement_result.resolved_font_family = resolution.face_descriptor.resolved_family_name;
        measurement_result.resolved_font_file_path = resolution.face_descriptor.font_file_path.string();

        if (resolution.resolution_status == FontResolutionStatus::NotFound) {
            measurement_result.is_valid = false;
            measurement_result.diagnostic_error_message = resolution.diagnostic_message;
            return measurement_result;
        }

        if (text_content.empty()) {
            measurement_result.width_in_points = 0.0f;
            measurement_result.is_valid = true;
            return measurement_result;
        }

        std::lock_guard<std::mutex> lock_guard_instance(metrics_mutex);
        std::string face_error_message;
        ResolvedFontFaceDescriptor active_face_descriptor = resolution.face_descriptor;
        CachedFontFaceEntry* active_face_entry =
            get_or_load_face_locked(active_face_descriptor, face_error_message);
        if (active_face_entry == nullptr) {
            measurement_result.is_valid = false;
            measurement_result.diagnostic_error_message = face_error_message;
            return measurement_result;
        }

        // Kiểm tra độ phủ glyph thực tế bằng FreeType khi chính sách cho phép thay thế phông
        if (missing_font_policy == MissingFontPolicy::SubstituteWithWarning) {
            const std::vector<char32_t> required_codepoints = extract_unique_visible_codepoints(text_content);
            if (!required_codepoints.empty()) {
                std::size_t best_missing_glyph_count =
                    count_missing_glyphs_in_face(active_face_entry->freetype_face, required_codepoints);

                if (best_missing_glyph_count > 0U) {
                    const std::string initial_face_key = build_face_cache_key(active_face_descriptor);
                    const std::vector<ResolvedFontFaceDescriptor> fallback_candidates =
                        FontCatalogResolver::get_global_font_catalog_resolver_instance()
                            .collect_glyph_fallback_candidates(is_bold, is_italic);

                    bool switched_face_for_glyph_coverage = false;
                    for (const ResolvedFontFaceDescriptor& candidate_descriptor : fallback_candidates) {
                        if (build_face_cache_key(candidate_descriptor) == initial_face_key) {
                            continue;
                        }
                        std::string candidate_load_error;
                        CachedFontFaceEntry* candidate_face_entry =
                            get_or_load_face_locked(candidate_descriptor, candidate_load_error);
                        if (candidate_face_entry == nullptr) {
                            continue;
                        }

                        const std::size_t candidate_missing_glyph_count =
                            count_missing_glyphs_in_face(candidate_face_entry->freetype_face, required_codepoints);
                        if (candidate_missing_glyph_count < best_missing_glyph_count) {
                            best_missing_glyph_count = candidate_missing_glyph_count;
                            active_face_entry = candidate_face_entry;
                            active_face_descriptor = candidate_descriptor;
                            switched_face_for_glyph_coverage = true;
                            if (best_missing_glyph_count == 0U) {
                                break;
                            }
                        }
                    }

                    if (switched_face_for_glyph_coverage) {
                        measurement_result.resolved_font_family = active_face_descriptor.resolved_family_name;
                        measurement_result.resolved_font_file_path = active_face_descriptor.font_file_path.string();
                        if (measurement_result.resolution_status == FontResolutionStatus::ExactMatch) {
                            measurement_result.resolution_status = FontResolutionStatus::FallbackDefault;
                        }
                    }
                }
            }
        }

        if (!configure_face_size_locked(active_face_entry, font_size_in_points, face_error_message)) {
            measurement_result.is_valid = false;
            measurement_result.diagnostic_error_message = face_error_message;
            return measurement_result;
        }

        hb_buffer_t* harfbuzz_buffer = hb_buffer_create();
        if (harfbuzz_buffer == nullptr) {
            measurement_result.is_valid = false;
            measurement_result.diagnostic_error_message = "Unable to create an hb_buffer_t for text measurement.";
            return measurement_result;
        }

        hb_buffer_add_utf8(
            harfbuzz_buffer,
            text_content.data(),
            static_cast<int>(text_content.size()),
            0,
            -1
        );
        if (!language_tag.empty()) {
            hb_buffer_set_language(
                harfbuzz_buffer,
                hb_language_from_string(language_tag.c_str(), static_cast<int>(language_tag.size()))
            );
        }
        hb_buffer_guess_segment_properties(harfbuzz_buffer);
        hb_shape(active_face_entry->harfbuzz_font, harfbuzz_buffer, nullptr, 0);

        unsigned int glyph_count = 0;
        const hb_glyph_info_t* glyph_infos = hb_buffer_get_glyph_infos(harfbuzz_buffer, &glyph_count);
        const hb_glyph_position_t* glyph_positions = hb_buffer_get_glyph_positions(harfbuzz_buffer, &glyph_count);

        float accumulated_width_in_points = 0.0f;
        std::size_t distinct_cluster_count = 0;
        std::uint32_t previous_cluster_index = 0;
        bool has_previous_cluster = false;

        for (unsigned int glyph_index = 0; glyph_index < glyph_count; ++glyph_index) {
            accumulated_width_in_points += static_cast<float>(glyph_positions[glyph_index].x_advance) / 64.0f;
            if (!has_previous_cluster || glyph_infos[glyph_index].cluster != previous_cluster_index) {
                ++distinct_cluster_count;
                previous_cluster_index = glyph_infos[glyph_index].cluster;
                has_previous_cluster = true;
            }
        }

        if (std::isfinite(character_spacing_in_points) &&
            character_spacing_in_points != 0.0f &&
            distinct_cluster_count > 0U) {
            accumulated_width_in_points +=
                character_spacing_in_points * static_cast<float>(distinct_cluster_count);
        }

        hb_buffer_destroy(harfbuzz_buffer);

        measurement_result.width_in_points = (accumulated_width_in_points > 0.0f) ? accumulated_width_in_points : 0.0f;
        measurement_result.is_valid = true;
        return measurement_result;
    }

    FontVerticalMetrics FreeTypeHarfBuzzMetricsProvider::get_font_vertical_metrics(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic,
        MissingFontPolicy missing_font_policy
    ) {
        FontVerticalMetrics vertical_metrics;

        if (!std::isfinite(font_size_in_points) || font_size_in_points <= 0.0f) {
            vertical_metrics.is_valid = false;
            vertical_metrics.diagnostic_error_message =
                "Invalid font size while querying vertical metrics (" +
                std::to_string(font_size_in_points) + " pt).";
            return vertical_metrics;
        }

        const FontResolutionResult resolution = resolve_font(
            font_family_name,
            is_bold,
            is_italic,
            missing_font_policy
        );
        vertical_metrics.resolution_status = resolution.resolution_status;
        vertical_metrics.resolved_font_family = resolution.face_descriptor.resolved_family_name;
        vertical_metrics.resolved_font_file_path = resolution.face_descriptor.font_file_path.string();

        if (resolution.resolution_status == FontResolutionStatus::NotFound) {
            vertical_metrics.is_valid = false;
            vertical_metrics.diagnostic_error_message = resolution.diagnostic_message;
            return vertical_metrics;
        }

        std::lock_guard<std::mutex> lock_guard_instance(metrics_mutex);
        std::string face_error_message;
        CachedFontFaceEntry* face_entry = get_or_load_face_locked(resolution.face_descriptor, face_error_message);
        if (face_entry == nullptr) {
            vertical_metrics.is_valid = false;
            vertical_metrics.diagnostic_error_message = face_error_message;
            return vertical_metrics;
        }

        if (!configure_face_size_locked(face_entry, font_size_in_points, face_error_message)) {
            vertical_metrics.is_valid = false;
            vertical_metrics.diagnostic_error_message = face_error_message;
            return vertical_metrics;
        }

        FT_Face freetype_face = face_entry->freetype_face;
        const unsigned int units_per_em = freetype_face->units_per_EM;
        float ascent_in_points = 0.0f;
        float signed_descent_in_points = 0.0f;
        float line_spacing_in_points = 0.0f;

        if (units_per_em > 0U) {
            const float design_units_to_points_scale =
                font_size_in_points / static_cast<float>(units_per_em);
            const TT_OS2* opentype_os2_table =
                static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(freetype_face, FT_SFNT_OS2));

            constexpr FT_UShort OPENTYPE_OS2_USE_TYPO_METRICS_FLAG = 0x0080U;
            if (opentype_os2_table != nullptr &&
                (opentype_os2_table->fsSelection & OPENTYPE_OS2_USE_TYPO_METRICS_FLAG) != 0U &&
                (opentype_os2_table->sTypoAscender > 0 || opentype_os2_table->sTypoDescender < 0)) {
                ascent_in_points =
                    static_cast<float>(opentype_os2_table->sTypoAscender) * design_units_to_points_scale;
                signed_descent_in_points =
                    static_cast<float>(opentype_os2_table->sTypoDescender) * design_units_to_points_scale;
                const float typographic_line_gap_in_points =
                    static_cast<float>(opentype_os2_table->sTypoLineGap) * design_units_to_points_scale;
                line_spacing_in_points =
                    (ascent_in_points - signed_descent_in_points) + typographic_line_gap_in_points;
            } else if (opentype_os2_table != nullptr &&
                       (opentype_os2_table->usWinAscent > 0U ||
                        opentype_os2_table->usWinDescent > 0U)) {
                ascent_in_points =
                    static_cast<float>(opentype_os2_table->usWinAscent) * design_units_to_points_scale;
                signed_descent_in_points =
                    -static_cast<float>(opentype_os2_table->usWinDescent) * design_units_to_points_scale;
                line_spacing_in_points = ascent_in_points - signed_descent_in_points;
            } else if (freetype_face->ascender > 0 || freetype_face->descender < 0) {
                ascent_in_points =
                    static_cast<float>(freetype_face->ascender) * design_units_to_points_scale;
                signed_descent_in_points =
                    static_cast<float>(freetype_face->descender) * design_units_to_points_scale;
                line_spacing_in_points =
                    static_cast<float>(freetype_face->height) * design_units_to_points_scale;
                if (line_spacing_in_points <= 0.0f) {
                    line_spacing_in_points = ascent_in_points - signed_descent_in_points;
                }
            }
        }

        if (line_spacing_in_points <= 0.0f) {
            const FT_Size_Metrics& size_metrics = freetype_face->size->metrics;
            ascent_in_points = static_cast<float>(size_metrics.ascender) / 64.0f;
            const float raw_descent_in_points = static_cast<float>(size_metrics.descender) / 64.0f;
            signed_descent_in_points =
                (raw_descent_in_points > 0.0f) ? -raw_descent_in_points : raw_descent_in_points;
            line_spacing_in_points = static_cast<float>(size_metrics.height) / 64.0f;
            if (line_spacing_in_points <= 0.0f) {
                line_spacing_in_points = ascent_in_points - signed_descent_in_points;
            }
        }

        vertical_metrics.ascent_in_points = ascent_in_points;
        vertical_metrics.descent_in_points = signed_descent_in_points;
        vertical_metrics.line_spacing_in_points = line_spacing_in_points;

        if (ascent_in_points <= 0.0f || line_spacing_in_points <= 0.0f) {
            vertical_metrics.is_valid = false;
            vertical_metrics.diagnostic_error_message =
                "Vertical metrics for font '" +
                resolution.face_descriptor.resolved_family_name + "' are invalid (<= 0.0f).";
            return vertical_metrics;
        }

        vertical_metrics.is_valid = true;
        return vertical_metrics;
    }

} // namespace CoreLogic