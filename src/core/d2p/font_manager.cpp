#include "core/d2p/FontManager.h"

namespace CoreLogic {

    namespace {
        // Khai báo hằng số tỷ lệ khung hình mặc định để vớt vát khi mất phông chữ
        const float DEFAULT_FALLBACK_FONT_ASPECT_RATIO = 0.5f;
    }

    FontManager& FontManager::get_global_font_manager_instance() {
        static FontManager global_font_manager_instance;
        return global_font_manager_instance;
    }

    std::size_t FontManager::calculate_utf8_character_code_point_count(const std::string& input_utf8_text_content) {
        std::size_t total_character_count = 0;
        std::size_t current_byte_index_position = 0;
        const std::size_t total_string_byte_length = input_utf8_text_content.length();

        while (current_byte_index_position < total_string_byte_length) {
            const unsigned char current_byte_value = static_cast<unsigned char>(input_utf8_text_content[current_byte_index_position]);

            if (current_byte_value < 0x80) {
                current_byte_index_position = current_byte_index_position + 1;
            } else if ((current_byte_value & 0xE0) == 0xC0) {
                current_byte_index_position = current_byte_index_position + 2;
            } else if ((current_byte_value & 0xF0) == 0xE0) {
                current_byte_index_position = current_byte_index_position + 3;
            } else if ((current_byte_value & 0xF8) == 0xF0) {
                current_byte_index_position = current_byte_index_position + 4;
            } else {
                current_byte_index_position = current_byte_index_position + 1;
            }

            total_character_count = total_character_count + 1;
        }

        return total_character_count;
    }

    PoDoFo::PdfFont* FontManager::get_or_load_font_pointer(const std::string& font_family_name) {
        auto font_cache_iterator = font_cache_map.find(font_family_name);

        if (font_cache_iterator != font_cache_map.end()) {
            return font_cache_iterator->second;
        }

        PoDoFo::PdfFont* loaded_font_pointer = temporary_measurement_document.GetFonts().SearchFont(font_family_name);
        
        if (loaded_font_pointer == nullptr) {
            loaded_font_pointer = temporary_measurement_document.GetFonts().SearchFont("Arial");
        }

        if (loaded_font_pointer != nullptr) {
            font_cache_map[font_family_name] = loaded_font_pointer;
        }

        return loaded_font_pointer;
    }

    float FontManager::calculate_text_width_in_points(
        const std::string& text_content, 
        const std::string& font_family_name, 
        float font_size_in_points
    ) {
        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name);

        if (current_font_pointer == nullptr) {
            std::size_t actual_unicode_character_count = calculate_utf8_character_code_point_count(text_content);
            // Khử magic number ở đây
            return actual_unicode_character_count * (font_size_in_points * DEFAULT_FALLBACK_FONT_ASPECT_RATIO);
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;

        return current_font_pointer->GetStringLength(text_content, current_text_state);
    }

} // Kết thúc không gian tên CoreLogic