#include "core/d2p/FontManager.h"

namespace CoreLogic {

    FontManager& FontManager::get_global_font_manager_instance() {
        static FontManager global_font_manager_instance;
        return global_font_manager_instance;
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
            return text_content.length() * (font_size_in_points * 0.5f);
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;

        return current_font_pointer->GetStringLength(text_content, current_text_state);
    }

} // Kết thúc không gian tên CoreLogic