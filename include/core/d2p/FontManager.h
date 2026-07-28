#pragma once
#include <string>
#include <unordered_map>
#include <podofo/podofo.h>

namespace CoreLogic {

    // Lớp quản lý phông chữ dạng Singleton, truy xuất toàn cục không cần truyền tham số qua lại
    class FontManager {
    private:
        PoDoFo::PdfMemDocument temporary_measurement_document;
        std::unordered_map<std::string, PoDoFo::PdfFont*> font_cache_map;

        // Constructor private để chống khởi tạo tự do
        FontManager() = default;
        ~FontManager() = default;

    public:
        // Cấm copy đối tượng Singleton
        FontManager(const FontManager&) = delete;
        FontManager& operator=(const FontManager&) = delete;

        // Phương thức lấy instance duy nhất của FontManager
        static FontManager& get_global_font_manager_instance();

        // Phương thức lấy con trỏ phông chữ từ bộ nhớ tạm hoặc tìm kiếm mới
        PoDoFo::PdfFont* get_or_load_font_pointer(const std::string& font_family_name);

        // Phương thức tính toán độ rộng của chuỗi văn bản theo đơn vị points
        float calculate_text_width_in_points(
            const std::string& text_content, 
            const std::string& font_family_name, 
            float font_size_in_points
        );
    };

} // Kết thúc không gian tên CoreLogic