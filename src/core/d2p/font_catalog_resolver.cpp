#include "core/d2p/FontCatalogResolver.h"
#include "core/d2p/LayoutLogger.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <process.h>
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif

namespace CoreLogic {

    namespace {

        constexpr const char* CACHE_VERSION_HEADER_LINE = "#CACHE_VERSION=3";

        std::string get_current_platform_tag() {
#ifdef _WIN32
            return "windows";
#elif defined(__APPLE__)
            return "macos";
#else
            return "linux";
#endif
        }

        std::string to_lowercase_ascii(const std::string& raw_string) {
            std::string lowercase_string = raw_string;
            for (char& current_character : lowercase_string) {
                current_character = static_cast<char>(
                    std::tolower(static_cast<unsigned char>(current_character))
                );
            }
            return lowercase_string;
        }

        std::string normalize_font_family_name(const std::string& raw_font_name) {
            std::string normalized_string;
            normalized_string.reserve(raw_font_name.size());
            for (char current_character : raw_font_name) {
                if (current_character != ' ' && current_character != '-' && current_character != '_') {
                    normalized_string += static_cast<char>(
                        std::tolower(static_cast<unsigned char>(current_character))
                    );
                }
            }
            return normalized_string;
        }

        std::string build_font_lookup_key(
            const std::string& normalized_family_name,
            bool is_bold,
            bool is_italic
        ) {
            return normalized_family_name +
                   "|b" + (is_bold ? "1" : "0") +
                   "|i" + (is_italic ? "1" : "0");
        }

        bool is_supported_font_extension(const std::filesystem::path& file_path) {
            const std::string lowercase_extension = to_lowercase_ascii(file_path.extension().string());
            return lowercase_extension == ".ttf" ||
                   lowercase_extension == ".otf" ||
                   lowercase_extension == ".ttc";
        }

#ifdef _WIN32
        std::string clean_registry_font_entry_name(const std::string& registry_value_name) {
            std::string cleaned_name = registry_value_name;
            const std::size_t bracket_position = cleaned_name.find('(');
            if (bracket_position != std::string::npos) {
                cleaned_name = cleaned_name.substr(0, bracket_position);
            }
            while (!cleaned_name.empty() && cleaned_name.back() == ' ') {
                cleaned_name.pop_back();
            }
            return cleaned_name;
        }

        std::string convert_windows_utf16_to_utf8(const std::wstring& input_utf16_string) {
            if (input_utf16_string.empty()) {
                return std::string();
            }

            const int required_buffer_size = WideCharToMultiByte(
                CP_UTF8,
                0,
                input_utf16_string.c_str(),
                static_cast<int>(input_utf16_string.length()),
                nullptr,
                0,
                nullptr,
                nullptr
            );

            if (required_buffer_size <= 0) {
                return std::string();
            }

            std::string output_utf8_string(static_cast<std::size_t>(required_buffer_size), '\0');
            WideCharToMultiByte(
                CP_UTF8,
                0,
                input_utf16_string.c_str(),
                static_cast<int>(input_utf16_string.length()),
                &output_utf8_string[0],
                required_buffer_size,
                nullptr,
                nullptr
            );

            return output_utf8_string;
        }

        std::wstring expand_windows_environment_variables(const std::wstring& input_path_string) {
            const DWORD required_buffer_size = ExpandEnvironmentStringsW(input_path_string.c_str(), nullptr, 0);
            if (required_buffer_size == 0) {
                return input_path_string;
            }

            std::vector<wchar_t> expanded_buffer(required_buffer_size);
            ExpandEnvironmentStringsW(input_path_string.c_str(), expanded_buffer.data(), required_buffer_size);
            return std::wstring(expanded_buffer.data());
        }
#endif

        std::uint64_t get_current_process_identifier() {
#ifdef _WIN32
            return static_cast<std::uint64_t>(_getpid());
#else
            return static_cast<std::uint64_t>(getpid());
#endif
        }

        std::filesystem::path get_current_executable_directory_path() {
#ifdef _WIN32
            std::vector<wchar_t> executable_path_buffer(1024, L'\0');
            while (true) {
                const DWORD copied_length = GetModuleFileNameW(
                    nullptr,
                    executable_path_buffer.data(),
                    static_cast<DWORD>(executable_path_buffer.size())
                );
                if (copied_length == 0) {
                    return {};
                }
                if (copied_length < static_cast<DWORD>(executable_path_buffer.size())) {
                    const std::filesystem::path executable_path(
                        std::wstring(executable_path_buffer.data(), copied_length)
                    );
                    return executable_path.parent_path();
                }
                if (executable_path_buffer.size() >= 32768U) {
                    return {};
                }
                executable_path_buffer.resize(executable_path_buffer.size() * 2U, L'\0');
            }
#elif defined(__APPLE__)
            uint32_t required_buffer_size = 0;
            _NSGetExecutablePath(nullptr, &required_buffer_size);
            if (required_buffer_size == 0) {
                return {};
            }
            std::vector<char> executable_path_buffer(required_buffer_size, '\0');
            if (_NSGetExecutablePath(executable_path_buffer.data(), &required_buffer_size) != 0) {
                return {};
            }
            std::error_code canonical_error;
            const std::filesystem::path canonical_executable_path = std::filesystem::canonical(
                std::filesystem::path(executable_path_buffer.data()),
                canonical_error
            );
            if (!canonical_error && !canonical_executable_path.empty()) {
                return canonical_executable_path.parent_path();
            }
            return std::filesystem::path(executable_path_buffer.data()).lexically_normal().parent_path();
#elif defined(__linux__)
            std::error_code symlink_error;
            const std::filesystem::path executable_path =
                std::filesystem::read_symlink("/proc/self/exe", symlink_error);
            if (symlink_error || executable_path.empty()) {
                return {};
            }
            return executable_path.parent_path();
#else
            return {};
#endif
        }

        std::filesystem::path resolve_user_font_cache_file_path() {
            constexpr const char* APPLICATION_CACHE_DIRECTORY_NAME = "DocxToPdfConverter";
            constexpr const char* CACHE_FILE_NAME = "font_catalog_cache.txt";

#ifdef _WIN32
            const wchar_t* local_application_data_environment = _wgetenv(L"LOCALAPPDATA");
            if (local_application_data_environment != nullptr &&
                local_application_data_environment[0] != L'\0') {
                return std::filesystem::path(local_application_data_environment) /
                       APPLICATION_CACHE_DIRECTORY_NAME /
                       CACHE_FILE_NAME;
            }
#elif defined(__APPLE__)
            const char* home_directory_environment = std::getenv("HOME");
            if (home_directory_environment != nullptr && home_directory_environment[0] != '\0') {
                return std::filesystem::path(home_directory_environment) /
                       "Library" /
                       "Caches" /
                       APPLICATION_CACHE_DIRECTORY_NAME /
                       CACHE_FILE_NAME;
            }
#else
            const char* xdg_cache_home_environment = std::getenv("XDG_CACHE_HOME");
            if (xdg_cache_home_environment != nullptr && xdg_cache_home_environment[0] != '\0') {
                return std::filesystem::path(xdg_cache_home_environment) /
                       APPLICATION_CACHE_DIRECTORY_NAME /
                       CACHE_FILE_NAME;
            }

            const char* home_directory_environment = std::getenv("HOME");
            if (home_directory_environment != nullptr && home_directory_environment[0] != '\0') {
                return std::filesystem::path(home_directory_environment) /
                       ".cache" /
                       APPLICATION_CACHE_DIRECTORY_NAME /
                       CACHE_FILE_NAME;
            }
#endif

            std::error_code temporary_directory_error;
            const std::filesystem::path temporary_directory =
                std::filesystem::temp_directory_path(temporary_directory_error);
            if (!temporary_directory_error && !temporary_directory.empty()) {
                return temporary_directory / APPLICATION_CACHE_DIRECTORY_NAME / CACHE_FILE_NAME;
            }

            return std::filesystem::path(CACHE_FILE_NAME);
        }

        std::filesystem::path resolve_assets_fonts_directory_path_internal() {
            std::vector<std::filesystem::path> candidate_search_paths;

            const std::filesystem::path executable_directory = get_current_executable_directory_path();
            if (!executable_directory.empty()) {
                candidate_search_paths.push_back(executable_directory / "assets" / "fonts");
                candidate_search_paths.push_back(executable_directory / ".." / "assets" / "fonts");
                candidate_search_paths.push_back(executable_directory / ".." / ".." / "assets" / "fonts");
            }

            std::error_code current_path_error;
            const std::filesystem::path current_working_directory =
                std::filesystem::current_path(current_path_error);
            if (!current_path_error && !current_working_directory.empty()) {
                candidate_search_paths.push_back(current_working_directory / "assets" / "fonts");
                candidate_search_paths.push_back(current_working_directory / ".." / "assets" / "fonts");
                candidate_search_paths.push_back(current_working_directory / ".." / ".." / "assets" / "fonts");
                candidate_search_paths.push_back(current_working_directory / "Debug" / "assets" / "fonts");
            }

            for (const std::filesystem::path& candidate_path : candidate_search_paths) {
                try {
                    if (std::filesystem::exists(candidate_path) &&
                        std::filesystem::is_directory(candidate_path)) {
                        return std::filesystem::canonical(candidate_path);
                    }
                } catch (const std::exception& exception_instance) {
                    LayoutLogger::get_global_logger_instance().log_warning(
                        "FontCatalogResolver",
                        "Khong the kiem tra duong dan ung vien '" + candidate_path.string() +
                        "': " + exception_instance.what()
                    );
                }
            }

            return {};
        }

        bool read_font_file_bytes(
            const std::filesystem::path& font_file_path,
            std::vector<unsigned char>& output_bytes
        ) {
            try {
                std::ifstream input_stream(font_file_path, std::ios::binary | std::ios::ate);
                if (!input_stream.is_open()) {
                    return false;
                }
                const std::streamsize file_size = input_stream.tellg();
                if (file_size <= 0) {
                    return false;
                }
                input_stream.seekg(0, std::ios::beg);
                output_bytes.resize(static_cast<std::size_t>(file_size));
                if (!input_stream.read(reinterpret_cast<char*>(output_bytes.data()), file_size)) {
                    output_bytes.clear();
                    return false;
                }
                return true;
            } catch (...) {
                output_bytes.clear();
                return false;
            }
        }

        void determine_face_style_flags(
            FT_Face inspected_face,
            bool& output_is_bold,
            bool& output_is_italic
        ) {
            output_is_bold = (inspected_face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
            output_is_italic = (inspected_face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;

            const auto* os2_table = static_cast<const TT_OS2*>(
                FT_Get_Sfnt_Table(inspected_face, FT_SFNT_OS2)
            );
            if (os2_table != nullptr &&
                os2_table->usWeightClass >= 100 &&
                os2_table->usWeightClass <= 1000) {
                if (os2_table->usWeightClass >= 600) {
                    output_is_bold = true;
                }
            }

            if (inspected_face->style_name != nullptr) {
                const std::string compact_style_name = normalize_font_family_name(inspected_face->style_name);
                if (!output_is_bold &&
                    (compact_style_name.find("bold") != std::string::npos ||
                     compact_style_name.find("black") != std::string::npos ||
                     compact_style_name.find("heavy") != std::string::npos ||
                     compact_style_name.find("demi") != std::string::npos ||
                     compact_style_name.find("semibold") != std::string::npos ||
                     compact_style_name.find("extrabold") != std::string::npos ||
                     compact_style_name.find("ultrabold") != std::string::npos)) {
                    output_is_bold = true;
                }
                if (!output_is_italic &&
                    (compact_style_name.find("italic") != std::string::npos ||
                     compact_style_name.find("oblique") != std::string::npos ||
                     compact_style_name.find("slanted") != std::string::npos)) {
                    output_is_italic = true;
                }
            }
        }

        int compute_face_candidate_priority_score(
            FT_Face inspected_face,
            bool is_bold,
            bool is_italic
        ) {
            int priority_score = 1000;

            const auto* os2_table = static_cast<const TT_OS2*>(
                FT_Get_Sfnt_Table(inspected_face, FT_SFNT_OS2)
            );
            if (os2_table != nullptr) {
                if (os2_table->usWeightClass >= 100 && os2_table->usWeightClass <= 1000) {
                    const int target_weight_class = is_bold ? 700 : 400;
                    const int weight_distance = std::abs(
                        static_cast<int>(os2_table->usWeightClass) - target_weight_class
                    );
                    priority_score -= weight_distance;
                }
                if (os2_table->usWidthClass >= 1 && os2_table->usWidthClass <= 9) {
                    const int width_distance = std::abs(static_cast<int>(os2_table->usWidthClass) - 5);
                    priority_score -= width_distance * 100;
                }
            }

            if (!FT_HAS_MULTIPLE_MASTERS(inspected_face)) {
                priority_score += 25;
            }

            const std::string compact_style_name = (inspected_face->style_name != nullptr)
                ? normalize_font_family_name(inspected_face->style_name)
                : std::string();

            // Thuong diem cho ten kieu dang chuan cua tung o (Bold/Italic)
            if (!is_bold && !is_italic) {
                if (compact_style_name.empty() ||
                    compact_style_name == "regular" ||
                    compact_style_name == "normal" ||
                    compact_style_name == "book" ||
                    compact_style_name == "roman") {
                    priority_score += 120;
                }
            } else if (is_bold && !is_italic) {
                if (compact_style_name == "bold") {
                    priority_score += 120;
                }
            } else if (!is_bold && is_italic) {
                if (compact_style_name == "italic" ||
                    compact_style_name == "oblique" ||
                    compact_style_name == "regularitalic" ||
                    compact_style_name == "normalitalic") {
                    priority_score += 120;
                }
            } else {
                if (compact_style_name == "bolditalic" ||
                    compact_style_name == "boldoblique") {
                    priority_score += 120;
                }
            }

            // Phat diem cac bien the be ngang (Condensed/Narrow/Expanded)
            if (compact_style_name.find("condensed") != std::string::npos ||
                compact_style_name.find("narrow") != std::string::npos ||
                compact_style_name.find("compressed") != std::string::npos ||
                compact_style_name.find("compact") != std::string::npos ||
                compact_style_name.find("expanded") != std::string::npos ||
                compact_style_name.find("extended") != std::string::npos ||
                compact_style_name.find("wide") != std::string::npos) {
                priority_score -= 250;
            }

            // Phat diem cac bien the do dam lech chuan trong cung o
            if (!is_bold) {
                if (compact_style_name.find("thin") != std::string::npos ||
                    compact_style_name.find("hairline") != std::string::npos ||
                    compact_style_name.find("extralight") != std::string::npos ||
                    compact_style_name.find("ultralight") != std::string::npos) {
                    priority_score -= 300;
                } else if (compact_style_name.find("light") != std::string::npos) {
                    priority_score -= 200;
                } else if (compact_style_name.find("medium") != std::string::npos) {
                    priority_score -= 120;
                }

                if (compact_style_name.find("black") != std::string::npos ||
                    compact_style_name.find("heavy") != std::string::npos ||
                    compact_style_name.find("semibold") != std::string::npos ||
                    compact_style_name.find("demibold") != std::string::npos ||
                    compact_style_name.find("extrabold") != std::string::npos ||
                    compact_style_name.find("ultrabold") != std::string::npos) {
                    priority_score -= 400;
                }
            } else {
                if (compact_style_name.find("black") != std::string::npos ||
                    compact_style_name.find("heavy") != std::string::npos) {
                    priority_score -= 250;
                } else if (compact_style_name.find("extrabold") != std::string::npos ||
                           compact_style_name.find("ultrabold") != std::string::npos) {
                    priority_score -= 180;
                } else if (compact_style_name.find("semibold") != std::string::npos ||
                           compact_style_name.find("demibold") != std::string::npos ||
                           compact_style_name.find("demi") != std::string::npos) {
                    priority_score -= 120;
                }
            }

            // Phat nhe cac bien the quang hoc (Display/Caption/Poster)
            if (compact_style_name.find("display") != std::string::npos ||
                compact_style_name.find("caption") != std::string::npos ||
                compact_style_name.find("subhead") != std::string::npos ||
                compact_style_name.find("poster") != std::string::npos ||
                compact_style_name.find("headline") != std::string::npos) {
                priority_score -= 80;
            }

            return priority_score;
        }

        void upsert_face_descriptor_by_priority(
            const std::string& family_name,
            const std::filesystem::path& font_file_path,
            long face_index,
            bool is_bold,
            bool is_italic,
            int candidate_priority_score,
            std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog,
            std::unordered_map<std::string, int>& catalog_candidate_priority_scores
        ) {
            const std::string normalized_family = normalize_font_family_name(family_name);
            if (normalized_family.empty()) {
                return;
            }
            const std::string lookup_key = build_font_lookup_key(normalized_family, is_bold, is_italic);
            const auto existing_score_iterator = catalog_candidate_priority_scores.find(lookup_key);
            if (existing_score_iterator != catalog_candidate_priority_scores.end() &&
                candidate_priority_score <= existing_score_iterator->second) {
                return;
            }

            ResolvedFontFaceDescriptor descriptor;
            descriptor.font_file_path = font_file_path;
            descriptor.face_index = face_index;
            descriptor.resolved_family_name = family_name;
            descriptor.is_bold = is_bold;
            descriptor.is_italic = is_italic;
            operating_system_font_catalog[lookup_key] = std::move(descriptor);
            catalog_candidate_priority_scores[lookup_key] = candidate_priority_score;
        }

        void index_font_file_with_freetype(
            const std::filesystem::path& font_file_path,
            FT_Library freetype_library_instance,
            std::unordered_set<std::string>& already_indexed_file_paths,
            std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog,
            std::unordered_map<std::string, int>& catalog_candidate_priority_scores
        ) {
            if (freetype_library_instance == nullptr || !is_supported_font_extension(font_file_path)) {
                return;
            }

            std::string canonical_key = font_file_path.lexically_normal().string();
            try {
                if (!std::filesystem::exists(font_file_path)) {
                    return;
                }
                canonical_key = std::filesystem::canonical(font_file_path).string();
            } catch (...) {
                return;
            }

            if (!already_indexed_file_paths.insert(canonical_key).second) {
                return;
            }

            std::vector<unsigned char> font_file_bytes;
            if (!read_font_file_bytes(font_file_path, font_file_bytes)) {
                LayoutLogger::get_global_logger_instance().log_warning(
                    "FontCatalogResolver",
                    "Khong the doc noi dung tap tin phong chu: '" + font_file_path.string() + "'."
                );
                return;
            }

            FT_Face initial_face = nullptr;
            const FT_Error initial_face_error = FT_New_Memory_Face(
                freetype_library_instance,
                font_file_bytes.data(),
                static_cast<FT_Long>(font_file_bytes.size()),
                0,
                &initial_face
            );

            if (initial_face_error != 0 || initial_face == nullptr) {
                LayoutLogger::get_global_logger_instance().log_warning(
                    "FontCatalogResolver",
                    "FreeType khong the khoi tao Face cho tap tin: '" + font_file_path.string() +
                    "'. Ma loi: " + std::to_string(initial_face_error)
                );
                return;
            }

            const FT_Long total_faces_in_collection = initial_face->num_faces;
            if (initial_face->family_name != nullptr) {
                bool is_bold = false;
                bool is_italic = false;
                determine_face_style_flags(initial_face, is_bold, is_italic);
                const int priority_score = compute_face_candidate_priority_score(
                    initial_face,
                    is_bold,
                    is_italic
                );
                upsert_face_descriptor_by_priority(
                    initial_face->family_name,
                    font_file_path,
                    0,
                    is_bold,
                    is_italic,
                    priority_score,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            }
            FT_Done_Face(initial_face);

            for (FT_Long face_index = 1; face_index < total_faces_in_collection; ++face_index) {
                FT_Face sub_face = nullptr;
                const FT_Error sub_face_error = FT_New_Memory_Face(
                    freetype_library_instance,
                    font_file_bytes.data(),
                    static_cast<FT_Long>(font_file_bytes.size()),
                    face_index,
                    &sub_face
                );
                if (sub_face_error == 0 && sub_face != nullptr) {
                    if (sub_face->family_name != nullptr) {
                        bool is_bold = false;
                        bool is_italic = false;
                        determine_face_style_flags(sub_face, is_bold, is_italic);
                        const int priority_score = compute_face_candidate_priority_score(
                            sub_face,
                            is_bold,
                            is_italic
                        );
                        upsert_face_descriptor_by_priority(
                            sub_face->family_name,
                            font_file_path,
                            face_index,
                            is_bold,
                            is_italic,
                            priority_score,
                            operating_system_font_catalog,
                            catalog_candidate_priority_scores
                        );
                    }
                    FT_Done_Face(sub_face);
                }
            }
        }

        void scan_font_directory_recursively_with_freetype(
            const std::filesystem::path& directory_path,
            FT_Library freetype_library_instance,
            std::unordered_set<std::string>& already_indexed_file_paths,
            std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog,
            std::unordered_map<std::string, int>& catalog_candidate_priority_scores
        ) {
            try {
                if (!std::filesystem::exists(directory_path) ||
                    !std::filesystem::is_directory(directory_path)) {
                    LayoutLogger::get_global_logger_instance().log_info(
                        "FontCatalogResolver",
                        "Thu muc phong chu khong ton tai tren he thong: '" + directory_path.string() + "'. Bo qua."
                    );
                    return;
                }

                for (const std::filesystem::directory_entry& directory_entry :
                     std::filesystem::recursive_directory_iterator(
                         directory_path,
                         std::filesystem::directory_options::skip_permission_denied)) {
                    try {
                        if (!directory_entry.is_regular_file()) {
                            continue;
                        }
                        index_font_file_with_freetype(
                            directory_entry.path(),
                            freetype_library_instance,
                            already_indexed_file_paths,
                            operating_system_font_catalog,
                            catalog_candidate_priority_scores
                        );
                    } catch (const std::exception& inner_exception) {
                        LayoutLogger::get_global_logger_instance().log_warning(
                            "FontCatalogResolver",
                            "Bo qua tap tin loi khi dang duyet: " + std::string(inner_exception.what())
                        );
                    }
                }
            } catch (const std::exception& exception_instance) {
                LayoutLogger::get_global_logger_instance().log_error(
                    "FontCatalogResolver",
                    "Ngoai le nghiem trong khi quet thu muc phong chu '" +
                    directory_path.string() + "': " + exception_instance.what()
                );
            }
        }

#ifdef _WIN32
        void scan_windows_registry_font_key(
            HKEY root_key,
            const wchar_t* sub_key_path,
            const std::filesystem::path& base_directory_path,
            FT_Library freetype_library_instance,
            std::unordered_set<std::string>& already_indexed_file_paths,
            std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog,
            std::unordered_map<std::string, int>& catalog_candidate_priority_scores
        ) {
            HKEY opened_registry_key = nullptr;
            const LONG open_result = RegOpenKeyExW(root_key, sub_key_path, 0, KEY_READ, &opened_registry_key);
            if (open_result != ERROR_SUCCESS) {
                LayoutLogger::get_global_logger_instance().log_warning(
                    "FontCatalogResolver",
                    "Khong the mo khoa Registry Windows de quet phong chu. Ma loi: " + std::to_string(open_result)
                );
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

                if (value_type == REG_SZ || value_type == REG_EXPAND_SZ) {
                    const std::wstring raw_font_display_name(value_name_buffer);
                    std::wstring raw_font_file_name(reinterpret_cast<wchar_t*>(value_data_buffer));

                    if (value_type == REG_EXPAND_SZ) {
                        raw_font_file_name = expand_windows_environment_variables(raw_font_file_name);
                    }

                    const std::string cleaned_registry_name = clean_registry_font_entry_name(
                        convert_windows_utf16_to_utf8(raw_font_display_name)
                    );
                    std::filesystem::path font_file_path(raw_font_file_name);
                    if (font_file_path.is_relative()) {
                        font_file_path = base_directory_path / font_file_path;
                    }

                    try {
                        if (std::filesystem::exists(font_file_path)) {
                            const std::size_t before_count = operating_system_font_catalog.size();
                            index_font_file_with_freetype(
                                font_file_path,
                                freetype_library_instance,
                                already_indexed_file_paths,
                                operating_system_font_catalog,
                                catalog_candidate_priority_scores
                            );
                            if (operating_system_font_catalog.size() == before_count && !cleaned_registry_name.empty()) {
                                LayoutLogger::get_global_logger_instance().log_debug(
                                    "FontCatalogResolver",
                                    "Muc Registry '" + cleaned_registry_name + "' khong bo sung face moi tu '" +
                                    font_file_path.string() + "'."
                                );
                            }
                        }
                    } catch (const std::exception& exception_instance) {
                        LayoutLogger::get_global_logger_instance().log_warning(
                            "FontCatalogResolver",
                            "Loi khi kiem tra tap tin phong tu Registry '" + font_file_path.string() +
                            "': " + exception_instance.what()
                        );
                    }
                }

                ++value_index;
            }

            RegCloseKey(opened_registry_key);
        }
#endif

        bool has_newer_font_in_assets_directory(
            const std::filesystem::path& assets_fonts_directory,
            const std::filesystem::file_time_type& cache_last_write_time
        ) {
            try {
                if (!std::filesystem::exists(assets_fonts_directory) ||
                    !std::filesystem::is_directory(assets_fonts_directory)) {
                    return false;
                }
                for (const std::filesystem::directory_entry& directory_entry :
                     std::filesystem::directory_iterator(assets_fonts_directory)) {
                    if (!directory_entry.is_regular_file()) {
                        continue;
                    }
                    if (!is_supported_font_extension(directory_entry.path())) {
                        continue;
                    }
                    if (directory_entry.last_write_time() > cache_last_write_time) {
                        return true;
                    }
                }
            } catch (const std::exception& exception_instance) {
                LayoutLogger::get_global_logger_instance().log_warning(
                    "FontCatalogResolver",
                    "Khong the kiem tra thoi gian sua doi trong assets/fonts: " +
                    std::string(exception_instance.what())
                );
            }
            return false;
        }

        bool load_font_catalog_from_disk_cache(
            const std::filesystem::path& cache_file_path,
            const std::filesystem::path& assets_fonts_directory,
            std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog
        ) {
            try {
                if (!std::filesystem::exists(cache_file_path)) {
                    LayoutLogger::get_global_logger_instance().log_info(
                        "FontCatalogResolver",
                        "Chua ton tai tap tin bo nho dem: '" + cache_file_path.string() +
                        "'. Se tien hanh quet he thong lan dau."
                    );
                    return false;
                }

                const std::filesystem::file_time_type cache_last_write_time =
                    std::filesystem::last_write_time(cache_file_path);
                if (!assets_fonts_directory.empty() &&
                    has_newer_font_in_assets_directory(assets_fonts_directory, cache_last_write_time)) {
                    LayoutLogger::get_global_logger_instance().log_info(
                        "FontCatalogResolver",
                        "Phat hien tap tin phong moi hon cache trong assets/fonts; huy bo cache cu de quet lai."
                    );
                    return false;
                }

                std::ifstream cache_input_stream(cache_file_path);
                if (!cache_input_stream.is_open()) {
                    LayoutLogger::get_global_logger_instance().log_error(
                        "FontCatalogResolver",
                        "Khong the mo tap tin bo nho dem tren dia: '" + cache_file_path.string() + "' de doc."
                    );
                    return false;
                }

                std::string platform_header_line;
                std::string version_header_line;
                if (!std::getline(cache_input_stream, platform_header_line) ||
                    !std::getline(cache_input_stream, version_header_line)) {
                    LayoutLogger::get_global_logger_instance().log_info(
                        "FontCatalogResolver",
                        "Tap tin cache thieu dong tieu de nen tang/phien ban; se quet lai he thong."
                    );
                    return false;
                }

                if (!platform_header_line.empty() && platform_header_line.back() == '\r') {
                    platform_header_line.pop_back();
                }
                if (!version_header_line.empty() && version_header_line.back() == '\r') {
                    version_header_line.pop_back();
                }

                const std::string expected_platform_header = "#PLATFORM=" + get_current_platform_tag();
                if (platform_header_line != expected_platform_header ||
                    version_header_line != CACHE_VERSION_HEADER_LINE) {
                    LayoutLogger::get_global_logger_instance().log_info(
                        "FontCatalogResolver",
                        "Cache phien ban cu hoac khac nen tang (" + platform_header_line + ", " +
                        version_header_line + "); se huy bo va quet lai."
                    );
                    return false;
                }

                std::string current_line;
                std::size_t loaded_entries_count = 0;

                while (std::getline(cache_input_stream, current_line)) {
                    if (!current_line.empty() && current_line.back() == '\r') {
                        current_line.pop_back();
                    }
                    if (current_line.empty()) {
                        continue;
                    }

                    std::vector<std::string> fields;
                    std::stringstream line_stream(current_line);
                    std::string field_token;
                    while (std::getline(line_stream, field_token, '\t')) {
                        fields.push_back(field_token);
                    }

                    if (fields.size() != 6U) {
                        continue;
                    }

                    const std::string& lookup_key = fields[0];
                    const std::filesystem::path font_file_path(fields[5]);
                    if (!std::filesystem::exists(font_file_path)) {
                        continue;
                    }

                    ResolvedFontFaceDescriptor descriptor;
                    try {
                        descriptor.face_index = std::stol(fields[1]);
                    } catch (...) {
                        continue;
                    }
                    descriptor.is_bold = (fields[2] == "1");
                    descriptor.is_italic = (fields[3] == "1");
                    descriptor.resolved_family_name = fields[4];
                    descriptor.font_file_path = font_file_path;

                    operating_system_font_catalog[lookup_key] = std::move(descriptor);
                    ++loaded_entries_count;
                }

                LayoutLogger::get_global_logger_instance().log_info(
                    "FontCatalogResolver",
                    "Da nap thanh cong " + std::to_string(loaded_entries_count) +
                    " muc phong chu tu tap tin cache phien ban 3."
                );
                return (loaded_entries_count > 0);
            } catch (const std::exception& exception_instance) {
                LayoutLogger::get_global_logger_instance().log_error(
                    "FontCatalogResolver",
                    "Ngoai le khi nap bo nho dem phong chu tu dia: " + std::string(exception_instance.what())
                );
                return false;
            }
        }

        void save_font_catalog_to_disk_cache(
            const std::filesystem::path& cache_file_path,
            const std::unordered_map<std::string, ResolvedFontFaceDescriptor>& operating_system_font_catalog
        ) {
            static std::atomic<std::uint64_t> cache_write_sequence_counter{ 0 };
            std::filesystem::path temporary_cache_file_path;

            try {
                const std::filesystem::path parent_directory = cache_file_path.parent_path();
                if (!parent_directory.empty()) {
                    std::filesystem::create_directories(parent_directory);
                }

                const std::uint64_t sequence_number =
                    cache_write_sequence_counter.fetch_add(1, std::memory_order_relaxed);
                const std::string temporary_file_name =
                    "font_catalog_cache."
                    + std::to_string(get_current_process_identifier())
                    + "."
                    + std::to_string(sequence_number)
                    + ".tmp";
                temporary_cache_file_path = parent_directory.empty()
                    ? std::filesystem::path(temporary_file_name)
                    : (parent_directory / temporary_file_name);

                {
                    std::ofstream cache_output_stream(temporary_cache_file_path, std::ios::out | std::ios::trunc);
                    if (!cache_output_stream.is_open()) {
                        LayoutLogger::get_global_logger_instance().log_error(
                            "FontCatalogResolver",
                            "Khong the khoi tao tap tin cache tam de ghi tai: '" +
                            temporary_cache_file_path.string() + "'"
                        );
                        return;
                    }

                    cache_output_stream << "#PLATFORM=" << get_current_platform_tag() << "\n";
                    cache_output_stream << CACHE_VERSION_HEADER_LINE << "\n";

                    for (const auto& [lookup_key, descriptor] : operating_system_font_catalog) {
                        cache_output_stream << lookup_key << '\t'
                                            << descriptor.face_index << '\t'
                                            << (descriptor.is_bold ? "1" : "0") << '\t'
                                            << (descriptor.is_italic ? "1" : "0") << '\t'
                                            << descriptor.resolved_family_name << '\t'
                                            << descriptor.font_file_path.string() << '\n';
                    }

                    cache_output_stream.flush();
                    const bool stream_failed_before_close = cache_output_stream.fail();
                    cache_output_stream.close();
                    if (stream_failed_before_close || cache_output_stream.fail()) {
                        std::error_code remove_error;
                        std::filesystem::remove(temporary_cache_file_path, remove_error);
                        LayoutLogger::get_global_logger_instance().log_error(
                            "FontCatalogResolver",
                            "Ghi du lieu vao tep cache tam that bai tai: '" +
                            temporary_cache_file_path.string() + "'"
                        );
                        return;
                    }
                }

                std::error_code rename_error;
                std::filesystem::rename(temporary_cache_file_path, cache_file_path, rename_error);
#ifdef _WIN32
                if (rename_error) {
                    std::error_code remove_target_error;
                    std::filesystem::remove(cache_file_path, remove_target_error);
                    rename_error.clear();
                    std::filesystem::rename(temporary_cache_file_path, cache_file_path, rename_error);
                }
#endif
                if (rename_error) {
                    std::error_code remove_error;
                    std::filesystem::remove(temporary_cache_file_path, remove_error);
                    LayoutLogger::get_global_logger_instance().log_error(
                        "FontCatalogResolver",
                        "Khong the doi ten nguyen tu tep cache '" + temporary_cache_file_path.string() +
                        "' sang '" + cache_file_path.string() + "': " + rename_error.message()
                    );
                    return;
                }

                LayoutLogger::get_global_logger_instance().log_info(
                    "FontCatalogResolver",
                    "Da luu thanh cong " + std::to_string(operating_system_font_catalog.size()) +
                    " muc phong chu xuong cache tai: " + cache_file_path.string()
                );
            } catch (const std::exception& exception_instance) {
                if (!temporary_cache_file_path.empty()) {
                    std::error_code remove_error;
                    std::filesystem::remove(temporary_cache_file_path, remove_error);
                }
                LayoutLogger::get_global_logger_instance().log_error(
                    "FontCatalogResolver",
                    "Ngoai le khi ghi bo nho dem phong chu xuong dia: " + std::string(exception_instance.what())
                );
            }
        }

        std::vector<std::string> get_metric_compatible_substitute_candidates(
            const std::string& requested_family_name
        ) {
            const std::string normalized_request = normalize_font_family_name(requested_family_name);

            if (normalized_request == "timesnewroman" || normalized_request == "times") {
                return { "Liberation Serif", "Tinos", "Noto Serif", "DejaVu Serif" };
            }
            if (normalized_request == "arial" || normalized_request == "helvetica") {
                return { "Liberation Sans", "Arimo", "Noto Sans", "DejaVu Sans" };
            }
            if (normalized_request == "couriernew" || normalized_request == "consolas" ||
                normalized_request == "courier") {
                return { "Liberation Mono", "Cousine", "Noto Sans Mono", "DejaVu Sans Mono" };
            }
            if (normalized_request == "calibri") {
                return { "Carlito", "Liberation Sans", "Noto Sans" };
            }
            if (normalized_request == "cambria") {
                return { "Caladea", "Liberation Serif", "Noto Serif" };
            }
            if (normalized_request == "cambriamath") {
                return {
                    "STIX Two Math",
                    "XITS Math",
                    "Latin Modern Math",
                    "Asana Math",
                    "DejaVu Math TeX Gyre",
                    "Noto Sans Math"
                };
            }
            if (normalized_request == "xitsmath" ||
                normalized_request == "asanamath" ||
                normalized_request == "latinmodernmath") {
                return {
                    "STIX Two Math",
                    "Cambria Math",
                    "DejaVu Math TeX Gyre",
                    "Noto Sans Math"
                };
            }
            if (normalized_request == "georgia") {
                return { "Gelasio", "Liberation Serif", "Noto Serif" };
            }
            if (normalized_request == "verdana" || normalized_request == "tahoma" ||
                normalized_request == "segoeui") {
                return { "DejaVu Sans", "Noto Sans", "Liberation Sans" };
            }
            if (normalized_request == "comicsansms") {
                return { "Comic Neue", "DejaVu Sans" };
            }
            if (normalized_request == "msgothic" || normalized_request == "mspgothic" ||
                normalized_request == "msuigothic" || normalized_request == "msmincho" ||
                normalized_request == "mspmincho" || normalized_request == "yugothic" ||
                normalized_request == "meiryo" || normalized_request == "segoeuisymbol" ||
                normalized_request == "wingdings" || normalized_request == "wingdings2" ||
                normalized_request == "wingdings3" || normalized_request == "webdings" ||
                normalized_request == "symbol") {
                return {
                    "Segoe UI Symbol",
                    "DejaVu Sans",
                    "Noto Sans Symbols 2",
                    "Noto Sans Symbols",
                    "Apple Symbols",
                    "FreeSans",
                    "Symbola",
                    "Liberation Sans",
                    "Noto Sans"
                };
            }
            return {};
        }

    } // namespace

    FontCatalogResolver& FontCatalogResolver::get_global_font_catalog_resolver_instance() {
        static FontCatalogResolver global_font_catalog_resolver_instance;
        return global_font_catalog_resolver_instance;
    }

    void FontCatalogResolver::initialize_catalog_if_needed_locked(bool bypass_disk_cache) {
        if (!bypass_disk_cache && is_catalog_initialized) {
            return;
        }

        const std::filesystem::path assets_fonts_directory = resolve_assets_fonts_directory_path_internal();
        const std::filesystem::path disk_cache_file_path = resolve_user_font_cache_file_path();

        if (!assets_fonts_directory.empty()) {
            LayoutLogger::get_global_logger_instance().log_info(
                "FontCatalogResolver",
                "Da xac dinh thu muc tai nguyen phong chu tai: '" + assets_fonts_directory.string() + "'."
            );
        } else {
            LayoutLogger::get_global_logger_instance().log_info(
                "FontCatalogResolver",
                "Khong tim thay thu muc assets/fonts; chi quet phong chu tu he dieu hanh."
            );
        }

        if (!bypass_disk_cache) {
            operating_system_font_catalog.clear();
            if (load_font_catalog_from_disk_cache(
                    disk_cache_file_path,
                    assets_fonts_directory,
                    operating_system_font_catalog)) {
                is_catalog_initialized = true;
                has_refreshed_from_operating_system_in_current_process = false;
                return;
            }
        }

        operating_system_font_catalog.clear();
        LayoutLogger::get_global_logger_instance().log_info(
            "FontCatalogResolver",
            "Bat dau quet he thong de lap chi muc phong chu toan dien..."
        );

        FT_Library freetype_library_instance = nullptr;
        const FT_Error freetype_init_error = FT_Init_FreeType(&freetype_library_instance);
        if (freetype_init_error == 0 && freetype_library_instance != nullptr) {
            std::unordered_set<std::string> already_indexed_file_paths;
            std::unordered_map<std::string, int> catalog_candidate_priority_scores;

            // Quet thu muc assets/fonts ban dia truoc de uu tien khi diem so bang nhau
            if (!assets_fonts_directory.empty()) {
                scan_font_directory_recursively_with_freetype(
                    assets_fonts_directory,
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            }

#ifdef _WIN32
            const char* windows_directory_environment = std::getenv("WINDIR");
            if (windows_directory_environment != nullptr) {
                const std::filesystem::path system_fonts_directory =
                    std::filesystem::path(windows_directory_environment) / "Fonts";

                scan_windows_registry_font_key(
                    HKEY_LOCAL_MACHINE,
                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                    system_fonts_directory,
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
                scan_font_directory_recursively_with_freetype(
                    system_fonts_directory,
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            } else {
                LayoutLogger::get_global_logger_instance().log_error(
                    "FontCatalogResolver",
                    "Bien moi truong WINDIR khong ton tai tren Windows."
                );
            }

            const char* local_app_data_environment = std::getenv("LOCALAPPDATA");
            if (local_app_data_environment != nullptr) {
                const std::filesystem::path user_fonts_directory =
                    std::filesystem::path(local_app_data_environment) / "Microsoft" / "Windows" / "Fonts";

                scan_windows_registry_font_key(
                    HKEY_CURRENT_USER,
                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
                    user_fonts_directory,
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
                scan_font_directory_recursively_with_freetype(
                    user_fonts_directory,
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            }
#elif defined(__APPLE__)
            scan_font_directory_recursively_with_freetype(
                "/System/Library/Fonts",
                freetype_library_instance,
                already_indexed_file_paths,
                operating_system_font_catalog,
                catalog_candidate_priority_scores
            );
            scan_font_directory_recursively_with_freetype(
                "/Library/Fonts",
                freetype_library_instance,
                already_indexed_file_paths,
                operating_system_font_catalog,
                catalog_candidate_priority_scores
            );

            const char* user_home_directory = std::getenv("HOME");
            if (user_home_directory != nullptr) {
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / "Library" / "Fonts",
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            }
#else
            scan_font_directory_recursively_with_freetype(
                "/usr/share/fonts",
                freetype_library_instance,
                already_indexed_file_paths,
                operating_system_font_catalog,
                catalog_candidate_priority_scores
            );
            scan_font_directory_recursively_with_freetype(
                "/usr/local/share/fonts",
                freetype_library_instance,
                already_indexed_file_paths,
                operating_system_font_catalog,
                catalog_candidate_priority_scores
            );

            const char* user_home_directory = std::getenv("HOME");
            if (user_home_directory != nullptr) {
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / ".local" / "share" / "fonts",
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
                scan_font_directory_recursively_with_freetype(
                    std::filesystem::path(user_home_directory) / ".fonts",
                    freetype_library_instance,
                    already_indexed_file_paths,
                    operating_system_font_catalog,
                    catalog_candidate_priority_scores
                );
            }
#endif

            FT_Done_FreeType(freetype_library_instance);
        } else {
            LayoutLogger::get_global_logger_instance().log_error(
                "FontCatalogResolver",
                "Khong the khoi tao thu vien FreeType. Ma loi: " + std::to_string(freetype_init_error)
            );
        }

        save_font_catalog_to_disk_cache(disk_cache_file_path, operating_system_font_catalog);
        is_catalog_initialized = true;
        has_refreshed_from_operating_system_in_current_process = true;
    }

    bool FontCatalogResolver::try_find_exact_or_regular_locked(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        ResolvedFontFaceDescriptor& output_descriptor
    ) const {
        const std::string normalized_family = normalize_font_family_name(font_family_name);
        if (normalized_family.empty()) {
            return false;
        }

        const std::string exact_variant_key = build_font_lookup_key(normalized_family, is_bold, is_italic);
        const auto exact_iterator = operating_system_font_catalog.find(exact_variant_key);
        if (exact_iterator != operating_system_font_catalog.end() &&
            std::filesystem::exists(exact_iterator->second.font_file_path)) {
            output_descriptor = exact_iterator->second;
            return true;
        }

        if (is_bold || is_italic) {
            const std::string regular_key = build_font_lookup_key(normalized_family, false, false);
            const auto regular_iterator = operating_system_font_catalog.find(regular_key);
            if (regular_iterator != operating_system_font_catalog.end() &&
                std::filesystem::exists(regular_iterator->second.font_file_path)) {
                output_descriptor = regular_iterator->second;
                return true;
            }
        }

        return false;
    }

    FontResolutionResult FontCatalogResolver::resolve_font_with_fallback_locked(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        bool allow_substitution
    ) {
        FontResolutionResult result;
        result.requested_family_name = font_family_name;

        if (font_family_name.empty()) {
            result.resolution_status = FontResolutionStatus::NotFound;
            result.diagnostic_message = "Ten phong chu yeu cau bi rong.";
            LayoutLogger::get_global_logger_instance().log_error(
                "FontCatalogResolver",
                result.diagnostic_message
            );
            return result;
        }

        initialize_catalog_if_needed_locked(false);

        // Nấc 1: Phông gốc
        if (try_find_exact_or_regular_locked(font_family_name, is_bold, is_italic, result.face_descriptor)) {
            result.resolution_status = FontResolutionStatus::ExactMatch;
            return result;
        }

        if (!has_refreshed_from_operating_system_in_current_process) {
            LayoutLogger::get_global_logger_instance().log_info(
                "FontCatalogResolver",
                "Khong tim thay phong goc '" + font_family_name +
                "' trong cache hien tai; tu dong quet lai phong chu he thong mot lan."
            );
            initialize_catalog_if_needed_locked(true);
            if (try_find_exact_or_regular_locked(font_family_name, is_bold, is_italic, result.face_descriptor)) {
                result.resolution_status = FontResolutionStatus::ExactMatch;
                return result;
            }
        }

        if (!allow_substitution) {
            result.resolution_status = FontResolutionStatus::NotFound;
            result.diagnostic_message =
                "Khong tim thay phong chu goc '" + font_family_name +
                "' (Bold: " + (is_bold ? "Co" : "Khong") +
                ", Italic: " + (is_italic ? "Co" : "Khong") + ").";
            return result;
        }

        // Nấc 2: Phông đồng kích thước (Metric-compatible)
        const std::vector<std::string> metric_candidates =
            get_metric_compatible_substitute_candidates(font_family_name);
        for (const std::string& candidate_family : metric_candidates) {
            if (try_find_exact_or_regular_locked(candidate_family, is_bold, is_italic, result.face_descriptor)) {
                result.resolution_status = FontResolutionStatus::MetricCompatibleSubstitute;
                result.diagnostic_message =
                    "Thay the phong '" + font_family_name + "' bang phong dong kich thuoc '" +
                    result.face_descriptor.resolved_family_name + "'.";
                return result;
            }
        }

        // Nấc 3: Phông dự phòng mặc định trên hệ thống hoặc assets/fonts
        const std::vector<std::string> default_fallback_families = {
            "Noto Sans", "Liberation Sans", "DejaVu Sans", "Noto Serif"
        };
        for (const std::string& fallback_family : default_fallback_families) {
            if (try_find_exact_or_regular_locked(fallback_family, is_bold, is_italic, result.face_descriptor)) {
                result.resolution_status = FontResolutionStatus::FallbackDefault;
                result.diagnostic_message =
                    "Thay the phong '" + font_family_name + "' bang phong du phong mac dinh '" +
                    result.face_descriptor.resolved_family_name + "'.";
                return result;
            }
        }

        for (const auto& [lookup_key, candidate_descriptor] : operating_system_font_catalog) {
            (void)lookup_key;
            if (!candidate_descriptor.is_bold && !candidate_descriptor.is_italic &&
                std::filesystem::exists(candidate_descriptor.font_file_path)) {
                result.face_descriptor = candidate_descriptor;
                result.resolution_status = FontResolutionStatus::FallbackDefault;
                result.diagnostic_message =
                    "Thay the phong '" + font_family_name + "' bang phong du phong san co '" +
                    result.face_descriptor.resolved_family_name + "'.";
                return result;
            }
        }

        for (const auto& [lookup_key, candidate_descriptor] : operating_system_font_catalog) {
            (void)lookup_key;
            if (std::filesystem::exists(candidate_descriptor.font_file_path)) {
                result.face_descriptor = candidate_descriptor;
                result.resolution_status = FontResolutionStatus::FallbackDefault;
                result.diagnostic_message =
                    "Thay the phong '" + font_family_name + "' bang phong du phong san co '" +
                    result.face_descriptor.resolved_family_name + "'.";
                return result;
            }
        }

        // Nấc 4: Không còn phông khả dụng nào
        result.resolution_status = FontResolutionStatus::NotFound;
        result.diagnostic_message =
            "Khong tim thay phong chu '" + font_family_name +
            "' va khong co bat ky phong thay the nao trong he thong hoac assets/fonts.";
        return result;
    }

    void FontCatalogResolver::force_refresh_catalog() {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        initialize_catalog_if_needed_locked(true);
    }

    bool FontCatalogResolver::is_font_available(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        const std::filesystem::path font_path = resolve_font_file_path(font_family_name, is_bold, is_italic);
        return !font_path.empty() && std::filesystem::exists(font_path);
    }

    std::filesystem::path FontCatalogResolver::resolve_font_file_path(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic
    ) {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        const FontResolutionResult result =
            resolve_font_with_fallback_locked(font_family_name, is_bold, is_italic, false);
        if (result.resolution_status == FontResolutionStatus::NotFound) {
            LayoutLogger::get_global_logger_instance().log_warning(
                "FontCatalogResolver",
                "Khong tim thay tap tin phong chu cho: '" + font_family_name +
                "' (Bold: " + (is_bold ? "Co" : "Khong") +
                ", Italic: " + (is_italic ? "Co" : "Khong") +
                ") trong danh ba he thong va assets/fonts."
            );
            return {};
        }
        return result.face_descriptor.font_file_path;
    }

    FontResolutionResult FontCatalogResolver::resolve_font_with_fallback(
        const std::string& font_family_name,
        bool is_bold,
        bool is_italic,
        bool allow_substitution
    ) {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        return resolve_font_with_fallback_locked(
            font_family_name,
            is_bold,
            is_italic,
            allow_substitution
        );
    }

    std::vector<ResolvedFontFaceDescriptor> FontCatalogResolver::collect_glyph_fallback_candidates(
        bool is_bold,
        bool is_italic
    ) {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        initialize_catalog_if_needed_locked();

        std::vector<ResolvedFontFaceDescriptor> fallback_candidates;
        std::unordered_set<std::string> visited_face_keys;

        const auto append_candidate_if_unique =
            [&](const ResolvedFontFaceDescriptor& descriptor) {
                if (descriptor.font_file_path.empty()) {
                    return;
                }
                std::error_code filesystem_error;
                if (!std::filesystem::exists(descriptor.font_file_path, filesystem_error)) {
                    return;
                }
                const std::string unique_face_key =
                    descriptor.font_file_path.string() + "#" + std::to_string(descriptor.face_index);
                if (!visited_face_keys.insert(unique_face_key).second) {
                    return;
                }
                fallback_candidates.push_back(descriptor);
            };

        const std::vector<std::string> prioritized_unicode_families = {
            "DejaVu Sans",
            "Segoe UI Symbol",
            "Noto Sans Symbols 2",
            "Noto Sans Symbols",
            "Apple Symbols",
            "FreeSans",
            "Symbola",
            "STIX Two Math",
            "DejaVu Serif",
            "Liberation Sans",
            "Noto Sans"
        };

        for (const std::string& candidate_family_name : prioritized_unicode_families) {
            ResolvedFontFaceDescriptor matched_descriptor;
            if (try_find_exact_or_regular_locked(
                    candidate_family_name,
                    is_bold,
                    is_italic,
                    matched_descriptor)) {
                append_candidate_if_unique(matched_descriptor);
            }
            if (is_bold || is_italic) {
                ResolvedFontFaceDescriptor regular_descriptor;
                if (try_find_exact_or_regular_locked(
                        candidate_family_name,
                        false,
                        false,
                        regular_descriptor)) {
                    append_candidate_if_unique(regular_descriptor);
                }
            }
        }

        constexpr std::size_t MAXIMUM_GLYPH_FALLBACK_CANDIDATES = 32;
        for (const auto& [lookup_key, descriptor] : operating_system_font_catalog) {
            (void)lookup_key;
            if (fallback_candidates.size() >= MAXIMUM_GLYPH_FALLBACK_CANDIDATES) {
                break;
            }
            if (descriptor.is_bold || descriptor.is_italic) {
                continue;
            }
            const std::string lowercase_extension =
                to_lowercase_ascii(descriptor.font_file_path.extension().string());
            if (lowercase_extension == ".ttc") {
                continue;
            }
            const std::string normalized_family =
                normalize_font_family_name(descriptor.resolved_family_name);
            const bool is_symbol_or_wide_unicode_family =
                normalized_family.find("symbol") != std::string::npos ||
                normalized_family.find("dejavu") != std::string::npos ||
                normalized_family.find("unifont") != std::string::npos ||
                normalized_family.find("freesans") != std::string::npos ||
                normalized_family.find("gothic") != std::string::npos ||
                normalized_family.find("mincho") != std::string::npos ||
                normalized_family.find("segoe") != std::string::npos ||
                normalized_family.find("arialunicode") != std::string::npos;
            if (is_symbol_or_wide_unicode_family) {
                append_candidate_if_unique(descriptor);
            }
        }

        return fallback_candidates;
    }

    std::size_t FontCatalogResolver::get_indexed_font_count() {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        initialize_catalog_if_needed_locked();
        return operating_system_font_catalog.size();
    }

    std::filesystem::path FontCatalogResolver::get_assets_fonts_directory_path() {
        return resolve_assets_fonts_directory_path_internal();
    }

    std::filesystem::path FontCatalogResolver::get_disk_cache_file_path() const {
        return resolve_user_font_cache_file_path();
    }

    std::vector<std::string> FontCatalogResolver::get_missing_common_font_families_locked() {
        initialize_catalog_if_needed_locked();

        struct EssentialFontGroup {
            std::string group_description;
            std::vector<std::string> candidate_families;
        };

        const std::vector<EssentialFontGroup> essential_groups = {
            { "Serif (Times New Roman / Liberation Serif / Tinos / Noto Serif)",
              { "Times New Roman", "Liberation Serif", "Tinos", "Noto Serif", "DejaVu Serif" } },
            { "Sans-Serif (Arial / Liberation Sans / Arimo / Noto Sans)",
              { "Arial", "Helvetica", "Liberation Sans", "Arimo", "Noto Sans", "DejaVu Sans" } },
            { "Monospace (Courier New / Liberation Mono / Cousine / Noto Sans Mono)",
              { "Courier New", "Consolas", "Liberation Mono", "Cousine", "Noto Sans Mono", "DejaVu Sans Mono" } },
            { "Calibri-Compatible (Calibri / Carlito / Liberation Sans / Noto Sans)",
              { "Calibri", "Carlito", "Liberation Sans", "Noto Sans" } },
            { "Cambria-Compatible (Cambria / Caladea / Liberation Serif / Noto Serif)",
              { "Cambria", "Caladea", "Liberation Serif", "Noto Serif" } },
            { "Wide Unicode / Vietnamese (Noto Sans / DejaVu Sans)",
              { "Noto Sans", "DejaVu Sans" } }
        };

        std::vector<std::string> missing_groups;
        ResolvedFontFaceDescriptor unused_descriptor;
        for (const EssentialFontGroup& group : essential_groups) {
            bool has_any_member = false;
            for (const std::string& candidate_family : group.candidate_families) {
                if (try_find_exact_or_regular_locked(candidate_family, false, false, unused_descriptor)) {
                    has_any_member = true;
                    break;
                }
            }
            if (!has_any_member) {
                missing_groups.push_back(group.group_description);
            }
        }

        return missing_groups;
    }

    std::vector<std::string> FontCatalogResolver::get_missing_common_font_families() {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        return get_missing_common_font_families_locked();
    }

    bool FontCatalogResolver::has_common_font_pack_ready() {
        std::lock_guard<std::mutex> lock_guard_instance(catalog_mutex);
        initialize_catalog_if_needed_locked();
        if (operating_system_font_catalog.empty()) {
            return false;
        }
        return get_missing_common_font_families_locked().empty();
    }

} // namespace CoreLogic
