#pragma once
#include <string>
#include <filesystem>
#include <unordered_map>

namespace CoreLogic {

    class FontCatalogResolver {
    private:
        std::unordered_map<std::string, std::filesystem::path> operating_system_font_catalog;
        bool is_catalog_initialized = false;

        FontCatalogResolver() = default;
        ~FontCatalogResolver() = default;

        void initialize_catalog_if_needed();

    public:
        FontCatalogResolver(const FontCatalogResolver&) = delete;
        FontCatalogResolver& operator=(const FontCatalogResolver&) = delete;

        static FontCatalogResolver& get_global_font_catalog_resolver_instance();

        // Tra cứu đường dẫn tập tin phông chữ thực tế từ bộ nhớ đệm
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
    };

} // Kết thúc không gian tên CoreLogic