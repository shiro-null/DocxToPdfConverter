#pragma once

#include <cstddef>
#include <filesystem>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace CoreLogic {

    enum class FontResolutionStatus {
        ExactMatch,
        MetricCompatibleSubstitute,
        FallbackDefault,
        NotFound
    };

    struct ResolvedFontFaceDescriptor {
        std::filesystem::path font_file_path;
        long face_index = 0;
        std::string resolved_family_name = "";
        bool is_bold = false;
        bool is_italic = false;
    };

    struct FontResolutionResult {
        FontResolutionStatus resolution_status = FontResolutionStatus::NotFound;
        std::string requested_family_name = "";
        ResolvedFontFaceDescriptor face_descriptor;
        std::string diagnostic_message = "";
    };

    class FontCatalogResolver {
    private:
        std::unordered_map<std::string, ResolvedFontFaceDescriptor> operating_system_font_catalog;
        bool is_catalog_initialized = false;
        bool has_refreshed_from_operating_system_in_current_process = false;
        std::mutex catalog_mutex;

        FontCatalogResolver() = default;
        ~FontCatalogResolver() = default;

        void initialize_catalog_if_needed_locked(bool bypass_disk_cache = false);

        bool try_find_exact_or_regular_locked(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            ResolvedFontFaceDescriptor& output_descriptor
        ) const;

        FontResolutionResult resolve_font_with_fallback_locked(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            bool allow_substitution
        );

        std::vector<std::string> get_missing_common_font_families_locked();

    public:
        FontCatalogResolver(const FontCatalogResolver&) = delete;
        FontCatalogResolver& operator=(const FontCatalogResolver&) = delete;

        static FontCatalogResolver& get_global_font_catalog_resolver_instance();

        // Tra cứu đường dẫn tập tin phông chữ thực tế (tương thích ngược: không tự ý thay thế phông khác)
        std::filesystem::path resolve_font_file_path(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic
        );

        // Kiểm tra xem phông chữ có tồn tại trong hệ thống hay không
        bool is_font_available(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic
        );

        // Ép buộc quét lại hệ điều hành và làm mới tập tin bộ nhớ đệm
        void force_refresh_catalog();

        // Giải quyết phông chữ theo cơ chế 4 nấc (chính xác -> đồng kích thước -> dự phòng -> không thấy)
        FontResolutionResult resolve_font_with_fallback(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            bool allow_substitution
        );

        // Thu thập danh sách ứng viên phông chữ có độ phủ Unicode/Symbol rộng để kiểm tra glyph bằng FreeType
        std::vector<ResolvedFontFaceDescriptor> collect_glyph_fallback_candidates(
            bool is_bold,
            bool is_italic
        );

        // Cổng kiểm tra tình trạng bộ phông phổ thông cho tầng CLI Bootstrap (Core 100% offline)
        std::size_t get_indexed_font_count();
        std::filesystem::path get_assets_fonts_directory_path();
        std::filesystem::path get_disk_cache_file_path() const;
        std::vector<std::string> get_missing_common_font_families();
        bool has_common_font_pack_ready();
    };

} // namespace CoreLogic