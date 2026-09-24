#include "core/d2p/FontCatalogResolver.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <unordered_map>
#include <string>
#include <exception>

#ifdef _WIN32
#include <windows.h>
#else
#include <ft2build.h>
#include FT_FREETYPE_H
#include <unistd.h>
#include <pwd.h>
#endif

namespace CoreLogic {

    namespace {

        std::string normalize_font_family_name(const std::string& raw_font_name) {
            std::string normalized_string = "";
            for (char current_character : raw_font_name) {
                if (current_character != ' ' && current_character != '-' && current_character != '_') {
                    normalized_string += static_cast<char>(std::tolower(static_cast<unsigned char>(current_character)));
                }
            }
            return normalized_string;
        }

        std::string clean_registry_font_entry_name(const std::string& registry_value_name) {
            std::string cleaned_name = registry_value_name;
            const std::size_t bracket_position = cleaned_name.find('(');
            if (bracket_position != std::string::npos) {
                cleaned_name = cleaned_name.substr(0, bracket_position);
            }
            while (cleaned_name.empty() == false && cleaned_name.back() == ' ') {
                cleaned_name.pop_back();
            }
            return cleaned_name;
        }

        std::filesystem::path resolve_assets_fonts_directory_path() {
            const std::vector<std::filesystem::path> candidate_search_paths = {
                std::filesystem::current_path() / "assets" / "fonts",
                std::filesystem::current_path() / ".." / ".." / "assets" / "fonts",
                std::filesystem::current_path() / "Debug" / "assets" / "fonts",
                std::filesystem::current_path() / ".." / "assets" / "fonts"
            };

            for (const auto& candidate_path : candidate_search_paths) {
                try {
                    if (std::filesystem::exists(candidate_path) == true && std::filesystem::is_directory(candidate_path) == true) {
                        return std::filesystem::canonical(candidate_path);
                    }
                } catch (const std::exception& exception_instance) {
                    std::cerr << "[FontCatalogResolver Warning] Khong the kiem tra duong dan ung vien '" 
                              << candidate_path.string() << "': " << exception_instance.what() << "\n";
                }
            }

            const std::filesystem::path default_created_path = std::filesystem::current_path() / "assets" / "fonts";
            try {
                std::filesystem::create_directories(default_created_path);
            } catch (const std::exception& exception_instance) {
                std::cerr << "[FontCatalogResolver Error] Khong the khoi tao thu muc assets/fonts mac dinh: " 
                          << exception_instance.what() << "\n";
            }
            return default_created_path;
        }

        bool load_font_catalog_from_disk_cache(
            const std::filesystem::path& cache_file_path,
            std::unordered_map<std::string, std::filesystem::path>& operating_system_font_catalog
        ) {
            try {
                if (std::filesystem::exists(cache_file_path) == false) {
                    std::cerr << "[FontCatalogResolver Info] Chua ton tai tap tin bo nho dem: '" 
                              << cache_file_path.string() << "'. Se tien hanh quet he thong lan dau.\n";
                    return false;
                }

                std::ifstream cache_input_stream(cache_file_path);
                if (cache_input_stream.is_open() == false) {
                    std::cerr << "[FontCatalogResolver Error] Khong the mo tap tin bo nho dem tren dia: '" 
                              << cache_file_path.string() << "' de doc.\n";
                    return false;
                }

                std::string current_line = "";
                std::size_t loaded_entries_count = 0;

                while (std::getline(cache_input_stream, current_line)) {
                    if (current_line.empty() == true) {
                        continue;
                    }
                    const std::size_t separator_position = current_line.find('=');
                    if (separator_position != std::string::npos) {
                        const std::string normalized_font_key = current_line.substr(0, separator_position);
                        const std::string font_path_string = current_line.substr(separator_position + 1);
                        const std::filesystem::path font_file_path(font_path_string);

                        if (std::filesystem::exists(font_file_path) == true) {
                            operating_system_font_catalog[normalized_font_key] = font_file_path;
                            loaded_entries_count = loaded_entries_count + 1;
                        } else {
                            std::cerr << "[FontCatalogResolver Warning] Duong dan phong chu trong cache khong con ton tai tren o dia: '" 
                                      << font_path_string << "' (Khoa: " << normalized_font_key << ")\n";
                        }
                    }
                }

                cache_input_stream.close();
                std::cerr << "[FontCatalogResolver Info] Da nap thanh cong " << loaded_entries_count 
                          << " muc phong chu tu tap tin bo nho dem tren dia.\n";
                return (loaded_entries_count > 0);
            } catch (const std::exception& exception_instance) {
                std::cerr << "[FontCatalogResolver Error] Ngoai le khi nap bo nho dem phong chu tu dia: " 
                          << exception_instance.what() << "\n";
                return false;
            }
        }

        void save_font_catalog_to_disk_cache(
            const std::filesystem::path& cache_file_path,
            const std::unordered_map<std::string, std::filesystem::path>& operating_system_font_catalog
        ) {
            try {
                if (cache_file_path.has_parent_path() == true) {
                    std::filesystem::create_directories(cache_file_path.parent_path());
                }

                std::ofstream cache_output_stream(cache_file_path, std::ios::out | std::ios::trunc);
                if (cache_output_stream.is_open() == false) {
                    std::cerr << "[FontCatalogResolver Error] Khong the khoi tao tap tin cache de ghi tai: '" 
                              << cache_file_path.string() << "'\n";
                    return;
                }

                for (const auto& [font_key, font_path] : operating_system_font_catalog) {
                    cache_output_stream << font_key << "=" << font_path.string() << "\n";
                }

                cache_output_stream.flush();
                cache_output_stream.close();

                std::cerr << "[FontCatalogResolver Info] Da luu thanh cong " << operating_system_font_catalog.size() 
                          << " muc phong chu xuong tap tin bo nho dem tai: " << cache_file_path.string() << "\n";
            } catch (const std::exception& exception_instance) {
                std::cerr << "[FontCatalogResolver Error] Ngoai le khi ghi bo nho dem phong chu xuong dia: " 
                          << exception_instance.what() << "\n";
            }
        }

#ifdef _WIN32
        void scan_windows_registry_font_key(
            HKEY root_key, 
            const wchar_t* sub_key_path, 
            const std::filesystem::path& base_directory_path,
            std::unordered_map<std::string, std::filesystem::path>& operating_system_font_catalog
        ) {
            HKEY opened_registry_key = nullptr;
            const LONG open_result = RegOpenKeyExW(root_key, sub_key_path, 0, KEY_READ, &opened_registry_key);
            if (open_result != ERROR_SUCCESS) {
                std::cerr << "[FontCatalogResolver Warning] Khong the mo khoa Registry Windows de quet phong chu. Ma loi: " 
                          << open_result << "\n";
                return;
            }

            DWORD value_index = 0;
            constexpr DWORD REGISTRY_VALUE_NAME_BUFFER_CAPACITY = 512;
            constexpr DWORD REGISTRY_VALUE_DATA_BUFFER_CAPACITY = 1024;

            wchar_t value_name_buffer[REGISTRY_VALUE_NAME_BUFFER_CAPACITY];
            BYTE value_data_buffer[REGISTRY_VALUE_DATA_BUFFER_CAPACITY];

            while (true) {
                DWORD value_name_length = REGISTRY_VALUE_NAME_BUFFER_CAPACITY;
                DWORD value_data_length = REGISTRY_VALUE_DATA_BUFFER_CAPACITY;
                DWORD value_type = 0;

                const LONG registry_enumeration_result = RegEnumValueW(
                    opened_registry_key,
                    value_index,
                    value_name_buffer,
                    &value_name_length,
                    nullptr,
                    &value_type,
                    value_data_buffer,
                    &value_data_length
                );

                if (registry_enumeration_result != ERROR_SUCCESS) {
                    break;
                }

                if (value_type == REG_SZ) {
                    const std::wstring raw_font_display_name(value_name_buffer);
                    const std::wstring raw_font_file_name(reinterpret_cast<wchar_t*>(value_data_buffer));

                    const std::string font_display_name_utf8(raw_font_display_name.begin(), raw_font_display_name.end());
                    std::filesystem::path font_file_path(raw_font_file_name);

                    if (font_file_path.is_relative() == true) {
                        font_file_path = base_directory_path / font_file_path;
                    }

                    try {
                        if (std::filesystem::exists(font_file_path) == true) {
                            std::string cleaned_font_name = clean_registry_font_entry_name(font_display_name_utf8);
                            operating_system_font_catalog[normalize_font_family_name(cleaned_font_name)] = font_file_path;

                            std::size_t ampersand_position = 0;
                            while ((ampersand_position = cleaned_font_name.find('&')) != std::string::npos) {
                                std::string single_font_name = cleaned_font_name.substr(0, ampersand_position);
                                while (single_font_name.empty() == false && single_font_name.back() == ' ') {
                                    single_font_name.pop_back();
                                }
                                operating_system_font_catalog[normalize_font_family_name(single_font_name)] = font_file_path;
                                cleaned_font_name = cleaned_font_name.substr(ampersand_position + 1);
                                while (cleaned_font_name.empty() == false && cleaned_font_name.front() == ' ') {
                                    cleaned_font_name.erase(cleaned_font_name.begin());
                                }
                            }
                            if (cleaned_font_name.empty() == false) {
                                operating_system_font_catalog[normalize_font_family_name(cleaned_font_name)] = font_file_path;
                            }
                        }
                    } catch (const std::exception& exception_instance) {
                        std::cerr << "[FontCatalogResolver Warning] Loi khi kiem tra tap tin phong tu Registry '" 
                                  << font_file_path.string() << "': " << exception_instance.what() << "\n";
                    }
                }

                value_index = value_index + 1;
            }

            RegCloseKey(opened_registry_key);
        }
#else
        void scan_font_directory_recursively_with_freetype(
            const std::filesystem::path& directory_path,
            FT_Library freetype_library_instance,
            std::unordered_map<std::string, std::filesystem::path>& operating_system_font_catalog
        ) {
            try {
                if (std::filesystem::exists(directory_path) == false || std::filesystem::is_directory(directory_path) == false) {
                    std::cerr << "[FontCatalogResolver Info] Thu muc phong chu khong ton tai tren he thong: '" 
                              << directory_path.string() << "'. Bo qua.\n";
                    return;
                }

                for (const auto& directory_entry : std::filesystem::recursive_directory_iterator(
                         directory_path, 
                         std::filesystem::directory_options::skip_permission_denied)) {
                    
                    try {
                        if (directory_entry.is_regular_file() == false) {
                            continue;
                        }

                        const std::filesystem::path current_file_path = directory_entry.path();
                        const std::string file_extension = current_file_path.extension().string();

                        if (file_extension != ".ttf" && file_extension != ".otf" && 
                            file_extension != ".ttc" && file_extension != ".TTF" && 
                            file_extension != ".OTF" && file_extension != ".TTC") {
                            continue;
                        }

                        FT_Face inspected_freetype_face = nullptr;
                        const FT_Error initial_face_error = FT_New_Face(
                            freetype_library_instance, 
                            current_file_path.string().c_str(), 
                            0, 
                            &inspected_freetype_face
                        );

                        if (initial_face_error != 0 || inspected_freetype_face == nullptr) {
                            std::cerr << "[FontCatalogResolver Warning] FreeType khong the khoi tao Face cho tap tin: '" 
                                      << current_file_path.string() << "'. Ma loi: " << initial_face_error << "\n";
                            continue;
                        }

                        const FT_Long total_faces_in_collection = inspected_freetype_face->num_faces;

                        if (inspected_freetype_face->family_name != nullptr) {
                            const std::string primary_family_name(inspected_freetype_face->family_name);
                            std::string style_suffix = "";
                            if (inspected_freetype_face->style_name != nullptr) {
                                style_suffix = inspected_freetype_face->style_name;
                            }

                            operating_system_font_catalog[normalize_font_family_name(primary_family_name)] = current_file_path;
                            operating_system_font_catalog[normalize_font_family_name(primary_family_name + style_suffix)] = current_file_path;
                        }
                        FT_Done_Face(inspected_freetype_face);

                        for (FT_Long face_index = 1; face_index < total_faces_in_collection; ++face_index) {
                            FT_Face collection_sub_face = nullptr;
                            const FT_Error sub_face_error = FT_New_Face(
                                freetype_library_instance, 
                                current_file_path.string().c_str(), 
                                face_index, 
                                &collection_sub_face
                            );
                            if (sub_face_error == 0 && collection_sub_face != nullptr) {
                                if (collection_sub_face->family_name != nullptr) {
                                    const std::string sub_family_name(collection_sub_face->family_name);
                                    std::string sub_style_suffix = "";
                                    if (collection_sub_face->style_name != nullptr) {
                                        sub_style_suffix = collection_sub_face->style_name;
                                    }

                                    operating_system_font_catalog[normalize_font_family_name(sub_family_name)] = current_file_path;
                                    operating_system_font_catalog[normalize_font_family_name(sub_family_name + sub_style_suffix)] = current_file_path;
                                }
                                FT_Done_Face(collection_sub_face);
                            }
                        }
                    } catch (const std::exception& inner_exception) {
                        std::cerr << "[FontCatalogResolver Warning] Bo qua tap tin loi khi dang duyet: " 
                                  << inner_exception.what() << "\n";
                    }
                }
            } catch (const std::exception& exception_instance) {
                std::cerr << "[FontCatalogResolver Error] Ngoai le nghiem trong khi quet thu muc phong chu '" 
                          << directory_path.string() << "': " << exception_instance.what() << "\n";
            }
        }
#endif

    } // Kết thúc không gian tên ẩn

    FontCatalogResolver& FontCatalogResolver::get_global_font_catalog_resolver_instance() {
        static FontCatalogResolver global_font_catalog_resolver_instance;
        return global_font_catalog_resolver_instance;
    }

    void FontCatalogResolver::initialize_catalog_if_needed() {
        if (is_catalog_initialized == true) {
            return;
        }

        const std::filesystem::path assets_fonts_directory = resolve_assets_fonts_directory_path();
        const std::filesystem::path disk_cache_file_path = assets_fonts_directory / "font_catalog_cache.txt";

        // BƯỚC 1: ĐỌC CACHE TỪ ASSETS/FONTS/FONT_CATALOG_CACHE.TXT
        if (load_font_catalog_from_disk_cache(disk_cache_file_path, operating_system_font_catalog) == true) {
            is_catalog_initialized = true;
            return;
        }

        // BƯỚC 2: QUÉT HỆ ĐIỀU HÀNH NẾU CHƯA CÓ CACHE
        std::cerr << "[FontCatalogResolver Info] Bat dau quet he thong de lap chi muc phong chu toan dien...\n";

#ifdef _WIN32
        const char* windows_directory_environment = std::getenv("WINDIR");
        if (windows_directory_environment != nullptr) {
            const std::filesystem::path system_fonts_directory = 
                std::filesystem::path(windows_directory_environment) / "Fonts";

            scan_windows_registry_font_key(
                HKEY_LOCAL_MACHINE, 
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 
                system_fonts_directory, 
                operating_system_font_catalog
            );
        } else {
            std::cerr << "[FontCatalogResolver Error] Bien moi truong WINDIR khong ton tai tren Windows.\n";
        }

        const char* local_app_data_environment = std::getenv("LOCALAPPDATA");
        if (local_app_data_environment != nullptr) {
            const std::filesystem::path user_fonts_directory = 
                std::filesystem::path(local_app_data_environment) / "Microsoft" / "Windows" / "Fonts";

            scan_windows_registry_font_key(
                HKEY_CURRENT_USER, 
                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 
                user_fonts_directory, 
                operating_system_font_catalog
            );
        }
#else
        FT_Library freetype_library_instance = nullptr;
        const FT_Error freetype_init_error = FT_Init_FreeType(&freetype_library_instance);
        if (freetype_init_error == 0 && freetype_library_instance != nullptr) {
#if defined(__APPLE__)
            scan_font_directory_recursively_with_freetype("/System/Library/Fonts", freetype_library_instance, operating_system_font_catalog);
            scan_font_directory_recursively_with_freetype("/Library/Fonts", freetype_library_instance, operating_system_font_catalog);

            const char* user_home_directory = std::getenv("HOME");
            if (user_home_directory != nullptr) {
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / "Library" / "Fonts", 
                    freetype_library_instance, 
                    operating_system_font_catalog
                );
            }
#else
            scan_font_directory_recursively_with_freetype("/usr/share/fonts", freetype_library_instance, operating_system_font_catalog);
            scan_font_directory_recursively_with_freetype("/usr/local/share/fonts", freetype_library_instance, operating_system_font_catalog);

            const char* user_home_directory = std::getenv("HOME");
            if (user_home_directory != nullptr) {
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / ".local" / "share" / "fonts", 
                    freetype_library_instance, 
                    operating_system_font_catalog
                );
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / ".fonts", 
                    freetype_library_instance, 
                    operating_system_font_catalog
                );
            }
#endif
            FT_Done_FreeType(freetype_library_instance);
        } else {
            std::cerr << "[FontCatalogResolver Error] Khong the khoi tao thu vien FreeType. Ma loi: " 
                      << freetype_init_error << "\n";
        }
#endif

        // QUÉT THƯ MỤC ASSETS/FONTS BẢN ĐỊA CỦA DỰ ÁN
        try {
            if (std::filesystem::exists(assets_fonts_directory) == true) {
                for (const auto& directory_entry : std::filesystem::directory_iterator(assets_fonts_directory)) {
                    if (directory_entry.is_regular_file() == true) {
                        const std::filesystem::path font_file_path = directory_entry.path();
                        const std::string file_extension = font_file_path.extension().string();

                        if (file_extension == ".ttf" || file_extension == ".otf" || file_extension == ".ttc") {
                            const std::string stem_name = font_file_path.stem().string();
                            operating_system_font_catalog[normalize_font_family_name(stem_name)] = font_file_path;
                        }
                    }
                }
            }
        } catch (const std::exception& exception_instance) {
            std::cerr << "[FontCatalogResolver Error] Ngoai le khi duyet thu muc assets/fonts: " 
                      << exception_instance.what() << "\n";
        }

        // BƯỚC 3: LƯU BỘ NHỚ ĐỆM RA TẬP TIN
        save_font_catalog_to_disk_cache(disk_cache_file_path, operating_system_font_catalog);

        is_catalog_initialized = true;
    }

    void FontCatalogResolver::force_refresh_catalog() {
        operating_system_font_catalog.clear();
        is_catalog_initialized = false;
        initialize_catalog_if_needed();
    }

    bool FontCatalogResolver::is_font_available(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        const std::filesystem::path font_path = resolve_font_file_path(font_family_name, is_bold, is_italic);
        return font_path.empty() == false && std::filesystem::exists(font_path) == true;
    }

    std::filesystem::path FontCatalogResolver::resolve_font_file_path(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        if (font_family_name.empty() == true) {
            std::cerr << "[FontCatalogResolver Error] Ten phong chu yeu cau bi rong.\n";
            return {};
        }

        initialize_catalog_if_needed();

        std::string variant_suffix = "";
        if (is_bold == true && is_italic == true) {
            variant_suffix = "bolditalic";
        } else if (is_bold == true) {
            variant_suffix = "bold";
        } else if (is_italic == true) {
            variant_suffix = "italic";
        }

        const std::string normalized_base_name = normalize_font_family_name(font_family_name);

        // 1. Tìm biến thể chính xác
        if (variant_suffix.empty() == false) {
            const auto variant_iterator = operating_system_font_catalog.find(normalized_base_name + variant_suffix);
            if (variant_iterator != operating_system_font_catalog.end()) {
                return variant_iterator->second;
            }
        }

        // 2. Tìm phông cơ sở chính xác
        const auto base_iterator = operating_system_font_catalog.find(normalized_base_name);
        if (base_iterator != operating_system_font_catalog.end()) {
            return base_iterator->second;
        }

        // BÁO LỖI VÀ TRẢ VỀ RỖNG ĐỂ CHỪA KHOẢNG TRẮNG, KHÔNG ÉP PHÔNG
        std::cerr << "[FontCatalogResolver Warning] Khong tim thay tap tin phong chu cho: '" 
                  << font_family_name << "' (Bold: " << (is_bold ? "Co" : "Khong") 
                  << ", Italic: " << (is_italic ? "Co" : "Khong") 
                  << ") trong danh ba he thong va assets/fonts. Tra ve rong de giu khoang trang.\n";
        return {};
    }

} // Kết thúc không gian tên CoreLogic