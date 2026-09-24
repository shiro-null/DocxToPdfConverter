#include "core/d2p/FontManager.h"
#include "core/d2p/FontCatalogResolver.h"
#include <podofo/main/PdfEncodingMapFactory.h>
#include <iostream>
#include <exception>

namespace CoreLogic {

    FontManager& FontManager::get_global_font_manager_instance() {
        static FontManager global_font_manager_instance;
        return global_font_manager_instance;
    }

    bool FontManager::is_font_available(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        return FontCatalogResolver::get_global_font_catalog_resolver_instance().is_font_available(
            font_family_name, 
            is_bold, 
            is_italic
        );
    }

    std::string FontManager::get_font_file_path(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        const std::filesystem::path resolved_font_path = 
            FontCatalogResolver::get_global_font_catalog_resolver_instance().resolve_font_file_path(
                font_family_name, 
                is_bold, 
                is_italic
            );
        return resolved_font_path.string();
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

    PoDoFo::PdfFont* FontManager::get_or_load_font_pointer(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        std::string cache_lookup_key = font_family_name;
        if (is_bold == true) {
            cache_lookup_key += "_bold";
        }
        if (is_italic == true) {
            cache_lookup_key += "_italic";
        }

        const auto font_cache_iterator = font_cache_map.find(cache_lookup_key);
        if (font_cache_iterator != font_cache_map.end()) {
            return font_cache_iterator->second;
        }

        const std::filesystem::path operating_system_font_path = 
            FontCatalogResolver::get_global_font_catalog_resolver_instance().resolve_font_file_path(
                font_family_name, 
                is_bold, 
                is_italic
            );

        if (operating_system_font_path.empty() == true) {
            std::cerr << "[FontManager Warning] Khong co duong dan tap tin phong chu hop le cho '" 
                      << font_family_name << "'. Tra ve con tro null de giu khoang trang.\n";
            return nullptr;
        }

        PoDoFo::PdfFont* loaded_font_pointer = nullptr;
        try {
            PoDoFo::PdfFontCreateParams creation_parameters;
            loaded_font_pointer = &(temporary_measurement_document.GetFonts().GetOrCreateFont(
                operating_system_font_path.string(),
                creation_parameters
            ));
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontManager Error] PoDoFo nem ngoai le khi khoi tao phong chu '" 
                      << font_family_name << "' tu duong dan '" << operating_system_font_path.string() 
                      << "': " << exception_instance.what() << "\n";
            return nullptr;
        } catch (...) {
            std::cerr << "[FontManager Critical] Ngoai le khong xac dinh khi khoi tao phong chu '" 
                      << font_family_name << "'.\n";
            return nullptr;
        }

        if (loaded_font_pointer != nullptr) {
            font_cache_map[cache_lookup_key] = loaded_font_pointer;
        }

        return loaded_font_pointer;
    }

    float FontManager::calculate_text_width_in_points(
        const std::string& text_content, 
        const std::string& font_family_name, 
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        if (text_content.empty() == true) {
            return 0.0f;
        }

        if (font_size_in_points <= 0.0f) {
            std::cerr << "[FontManager Error] Kich thuoc phong chu khong hop le (<= 0.0f): " 
                      << font_size_in_points << " pt cho doan chu: '" << text_content << "'. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer == nullptr) {
            std::cerr << "[FontManager Error] Khong the do do rong chuoi '" << text_content 
                      << "' vi con tro phong chu '" << font_family_name << "' bi null. Tra ve 0.0f de bao loi.\n";
            return 0.0f;
        }

        try {
            PoDoFo::PdfTextState current_text_state;
            current_text_state.FontSize = font_size_in_points;
            const double measured_length = current_font_pointer->GetStringLength(text_content, current_text_state);
            return static_cast<float>(measured_length);
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontManager Error] PoDoFo that bai khi do do rong chuoi '" 
                      << text_content << "': " << exception_instance.what() << ". Tra ve 0.0f.\n";
            return 0.0f;
        } catch (...) {
            std::cerr << "[FontManager Critical] Ngoai le khong xac dinh khi do do rong chuoi '" 
                      << text_content << "'. Tra ve 0.0f.\n";
            return 0.0f;
        }
    }

    float FontManager::get_font_line_spacing(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        if (font_size_in_points <= 0.0f) {
            std::cerr << "[FontManager Error] Kich thuoc phong chu khong hop le khi truy van LineSpacing: " 
                      << font_size_in_points << " pt. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer == nullptr) {
            std::cerr << "[FontManager Error] Khong the lay LineSpacing vi con tro phong chu '" 
                      << font_family_name << "' bi null. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;
        try {
            const double natural_line_spacing = current_font_pointer->GetLineSpacing(current_text_state);
            if (natural_line_spacing > 0.0) {
                return static_cast<float>(natural_line_spacing);
            }

            const double ascent_value = current_font_pointer->GetAscent(current_text_state);
            const double descent_value = current_font_pointer->GetDescent(current_text_state);
            const double total_em_box_height = ascent_value - descent_value;
            if (total_em_box_height > 0.0) {
                return static_cast<float>(total_em_box_height);
            }

            std::cerr << "[FontManager Error] PoDoFo tra ve LineSpacing va EmBox <= 0.0 cho phong chu: '" 
                      << font_family_name << "'. Tra ve 0.0f de Core xu ly bao luu.\n";
            return 0.0f;
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontManager Error] PoDoFo nem ngoai le khi truy van LineSpacing cho phong chu '" 
                      << font_family_name << "': " << exception_instance.what() << ". Tra ve 0.0f.\n";
            return 0.0f;
        } catch (...) {
            std::cerr << "[FontManager Critical] Ngoai le khong xac dinh khi truy van LineSpacing cho phong chu '" 
                      << font_family_name << "'. Tra ve 0.0f.\n";
            return 0.0f;
        }
    }

    float FontManager::get_font_ascent(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        if (font_size_in_points <= 0.0f) {
            std::cerr << "[FontManager Error] Kich thuoc phong chu khong hop le khi truy van Ascent: " 
                      << font_size_in_points << " pt. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer == nullptr) {
            std::cerr << "[FontManager Error] Khong the lay Ascent vi con tro phong chu '" 
                      << font_family_name << "' bi null. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;
        try {
            const double ascent_value = current_font_pointer->GetAscent(current_text_state);
            if (ascent_value > 0.0) {
                return static_cast<float>(ascent_value);
            }
            std::cerr << "[FontManager Error] PoDoFo tra ve Ascent <= 0.0 cho phong chu: '" 
                      << font_family_name << "'. Tra ve 0.0f.\n";
            return 0.0f;
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontManager Error] PoDoFo that bai khi truy van Ascent cho phong chu '" 
                      << font_family_name << "': " << exception_instance.what() << ". Tra ve 0.0f.\n";
            return 0.0f;
        } catch (...) {
            std::cerr << "[FontManager Critical] Ngoai le khong xac dinh khi truy van Ascent cho phong chu '" 
                      << font_family_name << "'. Tra ve 0.0f.\n";
            return 0.0f;
        }
    }

    float FontManager::get_font_descent(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        if (font_size_in_points <= 0.0f) {
            std::cerr << "[FontManager Error] Kich thuoc phong chu khong hop le khi truy van Descent: " 
                      << font_size_in_points << " pt. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer == nullptr) {
            std::cerr << "[FontManager Error] Khong the lay Descent vi con tro phong chu '" 
                      << font_family_name << "' bi null. Tra ve 0.0f.\n";
            return 0.0f;
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;
        try {
            return static_cast<float>(current_font_pointer->GetDescent(current_text_state));
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontManager Error] PoDoFo that bai khi truy van Descent cho phong chu '" 
                      << font_family_name << "': " << exception_instance.what() << ". Tra ve 0.0f.\n";
            return 0.0f;
        } catch (...) {
            std::cerr << "[FontManager Critical] Ngoai le khong xac dinh khi truy van Descent cho phong chu '" 
                      << font_family_name << "'. Tra ve 0.0f.\n";
            return 0.0f;
        }
    }

} // Kết thúc không gian tên CoreLogic