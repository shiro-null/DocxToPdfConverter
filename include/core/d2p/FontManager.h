#pragma once
#include <string>
#include <unordered_map>
#include <podofo/podofo.h>

namespace CoreLogic {

    class FontManager {
    private:
        PoDoFo::PdfMemDocument temporary_measurement_document;
        std::unordered_map<std::string, PoDoFo::PdfFont*> font_cache_map;

        FontManager() = default;
        ~FontManager() = default;

    public:
        FontManager(const FontManager&) = delete;
        FontManager& operator=(const FontManager&) = delete;

        static FontManager& get_global_font_manager_instance();

        PoDoFo::PdfFont* get_or_load_font_pointer(const std::string& font_family_name);

        // Hàm hỗ trợ đếm chuẩn số lượng ký tự Unicode trong chuỗi UTF-8
        std::size_t calculate_utf8_character_code_point_count(const std::string& input_utf8_text_content);

        float calculate_text_width_in_points(
            const std::string& text_content, 
            const std::string& font_family_name, 
            float font_size_in_points
        );
    };

} // Kết thúc không gian tên CoreLogic