#include "core/d2p/FontManager.h"
#include <podofo/main/PdfEncodingMapFactory.h>
#include <filesystem>
#include <iostream>
#include <cstdlib>
#include <algorithm>
#include <cmath>

namespace CoreLogic {

    namespace {
        std::filesystem::path find_operating_system_font_file_path(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic
        ) {
            std::string target_font_file_name = "times.ttf";

            if (font_family_name == "Times New Roman" || font_family_name == "Times") {
                if (is_bold == true && is_italic == true) {
                    target_font_file_name = "timesbi.ttf";
                } else if (is_bold == true) {
                    target_font_file_name = "timesbd.ttf";
                } else if (is_italic == true) {
                    target_font_file_name = "timesi.ttf";
                } else {
                    target_font_file_name = "times.ttf";
                }
            } else if (font_family_name == "Calibri") {
                if (is_bold == true && is_italic == true) {
                    target_font_file_name = "calibriz.ttf";
                } else if (is_bold == true) {
                    target_font_file_name = "calibrib.ttf";
                } else if (is_italic == true) {
                    target_font_file_name = "calibrii.ttf";
                } else {
                    target_font_file_name = "calibri.ttf";
                }
            } else if (font_family_name == "Tahoma") {
                if (is_bold == true) {
                    target_font_file_name = "tahomabd.ttf";
                } else {
                    target_font_file_name = "tahoma.ttf";
                }
            } else if (font_family_name == "Courier New" || font_family_name == "Courier") {
                if (is_bold == true && is_italic == true) {
                    target_font_file_name = "courbi.ttf";
                } else if (is_bold == true) {
                    target_font_file_name = "courbd.ttf";
                } else if (is_italic == true) {
                    target_font_file_name = "couri.ttf";
                } else {
                    target_font_file_name = "cour.ttf";
                }
            } else if (font_family_name == "Arial") {
                if (is_bold == true && is_italic == true) {
                    target_font_file_name = "arialbi.ttf";
                } else if (is_bold == true) {
                    target_font_file_name = "arialbd.ttf";
                } else if (is_italic == true) {
                    target_font_file_name = "ariali.ttf";
                } else {
                    target_font_file_name = "arial.ttf";
                }
            }

            #ifdef _WIN32
            const char* windows_directory_environment_variable = std::getenv("WINDIR");
            if (windows_directory_environment_variable != nullptr) {
                std::filesystem::path font_directory_path = std::filesystem::path(windows_directory_environment_variable) / "Fonts";
                std::filesystem::path full_font_file_path = font_directory_path / target_font_file_name;
                if (std::filesystem::exists(full_font_file_path) == true) {
                    return full_font_file_path;
                }
                std::filesystem::path fallback_font_file_path = font_directory_path / "times.ttf";
                if (std::filesystem::exists(fallback_font_file_path) == true) {
                    return fallback_font_file_path;
                }
            }
            #endif

            return {};
        }
    }

    FontManager& FontManager::get_global_font_manager_instance() {
        static FontManager global_font_manager_instance;
        return global_font_manager_instance;
    }

    std::string FontManager::get_font_file_path(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        std::filesystem::path resolved_font_path = find_operating_system_font_file_path(font_family_name, is_bold, is_italic);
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

        auto font_cache_iterator = font_cache_map.find(cache_lookup_key);
        if (font_cache_iterator != font_cache_map.end()) {
            return font_cache_iterator->second;
        }

        std::filesystem::path operating_system_font_path = find_operating_system_font_file_path(font_family_name, is_bold, is_italic);
        PoDoFo::PdfFont* loaded_font_pointer = nullptr;

        if (operating_system_font_path.empty() == false) {
            try {
                PoDoFo::PdfFontCreateParams creation_parameters;
                loaded_font_pointer = &(temporary_measurement_document.GetFonts().GetOrCreateFont(
                    operating_system_font_path.string(),
                    creation_parameters
                ));
            } catch (const std::exception& error_message) {
                std::cerr << "Loi khi nap phong chu trong CoreLogic: " << error_message.what() << "\n";
            }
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

        if (text_content == " ") {
            float minimum_space_width = font_size_in_points * (is_bold ? 0.35f : 0.28f);
            PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
            if (current_font_pointer != nullptr) {
                PoDoFo::PdfTextState current_text_state;
                current_text_state.FontSize = font_size_in_points;
                float measured_space_width = static_cast<float>(current_font_pointer->GetStringLength(" ", current_text_state));
                return std::max(measured_space_width, minimum_space_width);
            }
            return minimum_space_width;
        }

        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);

        if (current_font_pointer == nullptr) {
            std::size_t actual_unicode_character_count = calculate_utf8_character_code_point_count(text_content);
            return actual_unicode_character_count * (font_size_in_points * (is_bold ? 0.55f : 0.5f));
        }

        PoDoFo::PdfTextState current_text_state;
        current_text_state.FontSize = font_size_in_points;

        return static_cast<float>(current_font_pointer->GetStringLength(text_content, current_text_state));
    }

    float FontManager::get_font_line_spacing(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer != nullptr) {
            PoDoFo::PdfTextState current_text_state;
            current_text_state.FontSize = font_size_in_points;
            try {
                // 1. Ưu tiên lấy chiều cao dòng chuẩn từ bảng hhea của phông
                double natural_line_spacing = current_font_pointer->GetLineSpacing(current_text_state);
                if (natural_line_spacing > 0.0) {
                    return static_cast<float>(natural_line_spacing);
                }

                // 2. Dự phòng: Tính khoảng cách dòng từ độ chênh lệch Ascent và Descent
                double ascent_value = current_font_pointer->GetAscent(current_text_state);
                double descent_value = current_font_pointer->GetDescent(current_text_state);
                double total_em_box_height = ascent_value - descent_value;
                if (total_em_box_height > 0.0) {
                    return static_cast<float>(total_em_box_height);
                }
            } catch (...) {
            }
        }

        return font_size_in_points * 1.15f;
    }

    float FontManager::get_font_ascent(
        const std::string& font_family_name,
        float font_size_in_points,
        bool is_bold,
        bool is_italic
    ) {
        PoDoFo::PdfFont* current_font_pointer = get_or_load_font_pointer(font_family_name, is_bold, is_italic);
        if (current_font_pointer != nullptr) {
            PoDoFo::PdfTextState current_text_state;
            current_text_state.FontSize = font_size_in_points;
            try {
                double ascent_value = current_font_pointer->GetAscent(current_text_state);
                if (ascent_value > 0.0) {
                    return static_cast<float>(ascent_value);
                }
            } catch (...) {
            }
        }

        // Giá trị dự phòng theo tỷ lệ chuẩn typography khi tập tin phông chữ bị lỗi
        return font_size_in_points * 0.80f;
    }

} // Kết thúc không gian tên CoreLogic