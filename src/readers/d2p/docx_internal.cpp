#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_styles.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <pugixml.hpp>
#include <set>
#include <tuple>
#include <utility>

namespace DocumentReaders {
namespace internal {

namespace {

    std::string extractXmlLocalName(const char* qualified_name) {
        if (qualified_name == nullptr) {
            return "";
        }
        const std::string raw_name(qualified_name);
        const std::size_t colon_position = raw_name.find(':');
        return (colon_position == std::string::npos) ? raw_name : raw_name.substr(colon_position + 1);
    }

    bool isDefaultStyleAttributeEnabled(pugi::xml_attribute default_attribute) {
        if (!default_attribute) {
            return false;
        }
        const std::string attribute_value = default_attribute.as_string();
        return (attribute_value == "1" || attribute_value == "true" || attribute_value == "on");
    }

    bool isXmlBooleanFlagEnabled(pugi::xml_node flag_node) {
        if (!flag_node) {
            return false;
        }
        pugi::xml_attribute value_attribute = flag_node.attribute("w:val");
        if (!value_attribute) {
            return true;
        }
        const std::string attribute_value = convertAsciiToLowercase(value_attribute.as_string());
        return !(attribute_value == "0" || attribute_value == "false" || attribute_value == "off");
    }

    void parseSingleNumberingLevelNode(pugi::xml_node level_node, NumberingLevel& target_level) {
        if (!level_node) {
            return;
        }

        pugi::xml_node number_format_node = level_node.child("w:numFmt");
        if (number_format_node) {
            target_level.number_format = number_format_node.attribute("w:val").as_string("decimal");
        }

        pugi::xml_node level_text_node = level_node.child("w:lvlText");
        if (level_text_node) {
            target_level.level_text = level_text_node.attribute("w:val").as_string("%1.");
        }

        pugi::xml_node start_node = level_node.child("w:start");
        if (start_node && start_node.attribute("w:val")) {
            target_level.start_value = start_node.attribute("w:val").as_int(1);
        }

        pugi::xml_node restart_node = level_node.child("w:lvlRestart");
        if (restart_node && restart_node.attribute("w:val")) {
            target_level.restart_after_level = restart_node.attribute("w:val").as_int(-1);
        }

        pugi::xml_node legal_numbering_node = level_node.child("w:isLgl");
        if (legal_numbering_node) {
            target_level.is_legal_numbering = isXmlBooleanFlagEnabled(legal_numbering_node);
        }

        pugi::xml_node paragraph_style_node = level_node.child("w:pStyle");
        if (paragraph_style_node) {
            target_level.paragraph_style_id = paragraph_style_node.attribute("w:val").as_string();
        }

        pugi::xml_node indent_node = level_node.child("w:pPr").child("w:ind");
        if (indent_node) {
            pugi::xml_attribute left_attribute = indent_node.attribute("w:left");
            if (!left_attribute) {
                left_attribute = indent_node.attribute("w:start");
            }
            if (left_attribute) {
                target_level.indent_left_in_points = left_attribute.as_int() / 20.0f;
            }
            if (indent_node.attribute("w:hanging")) {
                target_level.hanging_indent_in_points = indent_node.attribute("w:hanging").as_int() / 20.0f;
            }
        }

        pugi::xml_node fonts_node = level_node.child("w:rPr").child("w:rFonts");
        if (fonts_node) {
            target_level.font_family = fonts_node.attribute("w:ascii").as_string();
            if (target_level.font_family.empty()) {
                target_level.font_family = fonts_node.attribute("w:hAnsi").as_string();
            }
            if (target_level.font_family.empty()) {
                target_level.font_family = fonts_node.attribute("w:eastAsia").as_string();
            }
            if (target_level.font_family.empty()) {
                target_level.font_family = fonts_node.attribute("w:cs").as_string();
            }
        }
    }

    void extractNumberingPropertiesFromParagraphPropertiesNode(
        pugi::xml_node paragraph_properties_node,
        int& out_numbering_id,
        int& out_level_index
    ) {
        if (!paragraph_properties_node) {
            return;
        }
        pugi::xml_node numbering_properties_node = paragraph_properties_node.child("w:numPr");
        if (!numbering_properties_node) {
            return;
        }
        pugi::xml_node numbering_id_node = numbering_properties_node.child("w:numId");
        if (numbering_id_node && numbering_id_node.attribute("w:val")) {
            out_numbering_id = numbering_id_node.attribute("w:val").as_int(0);
        }
        pugi::xml_node level_index_node = numbering_properties_node.child("w:ilvl");
        if (level_index_node && level_index_node.attribute("w:val")) {
            out_level_index = level_index_node.attribute("w:val").as_int(0);
        }
    }

    bool isNormalizedPathInGlossary(const std::string& lowercase_path) {
        if (lowercase_path == "glossary" || lowercase_path.rfind("glossary/", 0) == 0) {
            return true;
        }
        if (lowercase_path.find("/glossary/") != std::string::npos) {
            return true;
        }
        constexpr std::size_t suffix_length = 9; // "/glossary"
        return lowercase_path.size() >= suffix_length &&
            lowercase_path.compare(lowercase_path.size() - suffix_length, suffix_length, "/glossary") == 0;
    }

    bool endsWithPathBoundarySuffix(const std::string& lowercase_path, const std::string& lowercase_suffix) {
        if (lowercase_suffix.empty() || lowercase_path.size() < lowercase_suffix.size()) {
            return false;
        }
        const std::size_t prefix_length = lowercase_path.size() - lowercase_suffix.size();
        if (lowercase_path.compare(prefix_length, lowercase_suffix.size(), lowercase_suffix) != 0) {
            return false;
        }
        return prefix_length == 0 || lowercase_path[prefix_length - 1] == '/';
    }

    std::string computeContentDirectoryRelativePrefix(const DocxPackageContext& package_context) {
        if (package_context.content_directory.empty() || package_context.package_root_directory.empty()) {
            return "";
        }
        return convertAsciiToLowercase(convertDiskPathToPackageRelative(
            package_context.package_root_directory,
            package_context.content_directory
        ));
    }

} // namespace

std::string convertAsciiToLowercase(std::string input_text) {
    std::transform(
        input_text.begin(),
        input_text.end(),
        input_text.begin(),
        [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        }
    );
    return input_text;
}

std::string normalizePackageEntryPath(std::string raw_path) {
    for (char& current_character : raw_path) {
        if (current_character == '\\') {
            current_character = '/';
        }
    }
    std::string normalized_path = std::filesystem::path(raw_path).lexically_normal().generic_string();
    while (normalized_path.rfind("./", 0) == 0) {
        normalized_path.erase(0, 2);
    }
    while (!normalized_path.empty() && normalized_path.front() == '/') {
        normalized_path.erase(0, 1);
    }
    if (normalized_path == ".") {
        return "";
    }
    return convertAsciiToLowercase(std::move(normalized_path));
}

bool containsGlossaryDirectorySegment(const std::string& raw_path) {
    return isNormalizedPathInGlossary(normalizePackageEntryPath(raw_path));
}

std::string convertDiskPathToPackageRelative(
    const std::filesystem::path& package_root_directory,
    const std::filesystem::path& disk_path
) {
    if (package_root_directory.empty() || disk_path.empty()) {
        return "";
    }
    const std::filesystem::path normalized_root = package_root_directory.lexically_normal();
    const std::filesystem::path normalized_target = disk_path.lexically_normal();
    std::string relative_path_string = normalized_target.lexically_relative(normalized_root).generic_string();
    while (relative_path_string.rfind("./", 0) == 0) {
        relative_path_string.erase(0, 2);
    }
    while (!relative_path_string.empty() && relative_path_string.front() == '/') {
        relative_path_string.erase(0, 1);
    }
    if (relative_path_string.empty() ||
        relative_path_string == "." ||
        relative_path_string.rfind("..", 0) == 0) {
        return "";
    }
    return relative_path_string;
}

bool DocxPackageContext::tryFindExactFile(
    const std::string& target_path,
    std::string& out_file_content,
    std::string* out_resolved_path
) const {
    const std::string normalized_target_path = normalizePackageEntryPath(target_path);
    if (normalized_target_path.empty()) {
        return false;
    }

    for (const auto& [cached_path, file_content] : xml_cache) {
        if (normalizePackageEntryPath(cached_path) == normalized_target_path) {
            out_file_content = file_content;
            if (out_resolved_path != nullptr) {
                *out_resolved_path = cached_path;
            }
            return true;
        }
    }
    return false;
}

bool DocxPackageContext::tryFindFile(
    const std::string& target_name,
    std::string& out_file_content,
    std::string* out_resolved_path
) const {
    if (tryFindExactFile(target_name, out_file_content, out_resolved_path)) {
        return true;
    }

    const std::string normalized_target_name = normalizePackageEntryPath(target_name);
    if (normalized_target_name.empty()) {
        return false;
    }

    const bool target_explicitly_mentions_glossary =
        isNormalizedPathInGlossary(normalized_target_name);
    const std::string content_directory_prefix = computeContentDirectoryRelativePrefix(*this);

    using CandidateRank = std::tuple<bool, std::size_t, std::size_t, std::string>;
    bool has_best_candidate = false;
    CandidateRank best_candidate_rank;
    const std::string* best_cached_path_pointer = nullptr;
    const std::string* best_file_content_pointer = nullptr;

    for (const auto& [cached_path, file_content] : xml_cache) {
        const std::string lowercase_candidate_path = normalizePackageEntryPath(cached_path);
        if (!target_explicitly_mentions_glossary &&
            isNormalizedPathInGlossary(lowercase_candidate_path)) {
            continue;
        }
        if (!endsWithPathBoundarySuffix(lowercase_candidate_path, normalized_target_name)) {
            continue;
        }

        bool is_outside_content_directory = false;
        if (!content_directory_prefix.empty()) {
            const bool is_exact_prefix = (lowercase_candidate_path == content_directory_prefix);
            const bool is_nested_under_prefix =
                lowercase_candidate_path.rfind(content_directory_prefix + "/", 0) == 0;
            is_outside_content_directory = !(is_exact_prefix || is_nested_under_prefix);
        }

        const std::size_t directory_depth = static_cast<std::size_t>(
            std::count(lowercase_candidate_path.begin(), lowercase_candidate_path.end(), '/')
        );
        const CandidateRank current_rank{
            is_outside_content_directory,
            directory_depth,
            lowercase_candidate_path.size(),
            lowercase_candidate_path
        };

        if (!has_best_candidate || current_rank < best_candidate_rank) {
            has_best_candidate = true;
            best_candidate_rank = current_rank;
            best_cached_path_pointer = &cached_path;
            best_file_content_pointer = &file_content;
        }
    }

    if (!has_best_candidate) {
        return false;
    }

    out_file_content = *best_file_content_pointer;
    if (out_resolved_path != nullptr) {
        *out_resolved_path = *best_cached_path_pointer;
    }
    return true;
}

std::string DocxPackageContext::findFile(std::string target_name) const {
    std::string resolved_content;
    if (tryFindFile(target_name, resolved_content)) {
        return resolved_content;
    }
    return "";
}

// ============================================================
// ThemeFonts
// ============================================================
void ThemeFonts::load(const std::string& theme_xml_content) {
    if (theme_xml_content.empty()) {
        return;
    }

    pugi::xml_document document;
    if (!document.load_string(theme_xml_content.c_str())) {
        return;
    }

    pugi::xml_node font_scheme_node = document.child("a:theme").child("a:themeElements").child("a:fontScheme");
    if (!font_scheme_node) {
        return;
    }

    pugi::xml_node major_font_node = font_scheme_node.child("a:majorFont");
    if (major_font_node) {
        major_latin_font = major_font_node.child("a:latin").attribute("typeface").as_string();
        major_east_asia_font = major_font_node.child("a:ea").attribute("typeface").as_string();
    }

    pugi::xml_node minor_font_node = font_scheme_node.child("a:minorFont");
    if (minor_font_node) {
        minor_latin_font = minor_font_node.child("a:latin").attribute("typeface").as_string();
        minor_east_asia_font = minor_font_node.child("a:ea").attribute("typeface").as_string();
    }
}

std::string ThemeFonts::resolve(const std::string& theme_name) const {
    if (theme_name == "majorHAnsi" || theme_name == "majorAscii") {
        return major_latin_font;
    }
    if (theme_name == "minorHAnsi" || theme_name == "minorAscii") {
        return minor_latin_font;
    }
    if (theme_name == "majorEastAsia") {
        return major_east_asia_font;
    }
    if (theme_name == "minorEastAsia") {
        return minor_east_asia_font;
    }
    return "";
}

// ============================================================
// NumberingDefinition
// ============================================================
void NumberingDefinition::load(const std::string& numbering_xml_content) {
    numbering_id_to_abstract_id_.clear();
    abstract_numbering_levels_.clear();
    effective_numbering_levels_.clear();
    style_id_to_numbering_binding_.clear();

    if (numbering_xml_content.empty()) {
        return;
    }

    pugi::xml_document document;
    if (!document.load_string(numbering_xml_content.c_str())) {
        return;
    }

    pugi::xml_node numbering_node = document.child("w:numbering");
    if (!numbering_node) {
        return;
    }

    std::map<std::string, int> style_link_to_abstract_id;
    std::map<int, std::string> abstract_id_to_num_style_link;

    for (pugi::xml_node abstract_node = numbering_node.child("w:abstractNum");
         abstract_node;
         abstract_node = abstract_node.next_sibling("w:abstractNum")) {
        const int abstract_id = abstract_node.attribute("w:abstractNumId").as_int(-1);
        if (abstract_id < 0) {
            continue;
        }

        pugi::xml_node style_link_node = abstract_node.child("w:styleLink");
        if (style_link_node) {
            const std::string link_name = style_link_node.attribute("w:val").as_string();
            if (!link_name.empty()) {
                style_link_to_abstract_id[link_name] = abstract_id;
            }
        }

        pugi::xml_node num_style_link_node = abstract_node.child("w:numStyleLink");
        if (num_style_link_node) {
            const std::string target_link_name = num_style_link_node.attribute("w:val").as_string();
            if (!target_link_name.empty()) {
                abstract_id_to_num_style_link[abstract_id] = target_link_name;
            }
        }

        std::array<NumberingLevel, 9> levels;
        for (pugi::xml_node level_node = abstract_node.child("w:lvl");
             level_node;
             level_node = level_node.next_sibling("w:lvl")) {
            const int level_index = level_node.attribute("w:ilvl").as_int(-1);
            if (level_index < 0 || level_index >= 9) {
                continue;
            }
            parseSingleNumberingLevelNode(level_node, levels[static_cast<std::size_t>(level_index)]);
        }
        abstract_numbering_levels_[abstract_id] = levels;
    }

    // Giải quyết liên kết w:numStyleLink -> w:styleLink giữa các định nghĩa danh sách trừu tượng
    for (const auto& [consumer_abstract_id, initial_link_name] : abstract_id_to_num_style_link) {
        std::string current_link_name = initial_link_name;
        std::set<std::string> visited_links;
        while (!current_link_name.empty() && visited_links.insert(current_link_name).second) {
            const auto target_abstract_iterator = style_link_to_abstract_id.find(current_link_name);
            if (target_abstract_iterator == style_link_to_abstract_id.end()) {
                break;
            }
            const int target_abstract_id = target_abstract_iterator->second;
            const auto chained_link_iterator = abstract_id_to_num_style_link.find(target_abstract_id);
            if (chained_link_iterator != abstract_id_to_num_style_link.end()) {
                current_link_name = chained_link_iterator->second;
                continue;
            }
            const auto levels_iterator = abstract_numbering_levels_.find(target_abstract_id);
            if (levels_iterator != abstract_numbering_levels_.end()) {
                abstract_numbering_levels_[consumer_abstract_id] = levels_iterator->second;
            }
            break;
        }
    }

    for (pugi::xml_node number_node = numbering_node.child("w:num");
         number_node;
         number_node = number_node.next_sibling("w:num")) {
        const int numbering_id = number_node.attribute("w:numId").as_int(-1);
        pugi::xml_node abstract_id_node = number_node.child("w:abstractNumId");
        if (numbering_id < 0 || !abstract_id_node) {
            continue;
        }
        const int abstract_id = abstract_id_node.attribute("w:val").as_int(-1);
        numbering_id_to_abstract_id_[numbering_id] = abstract_id;

        const auto abstract_levels_iterator = abstract_numbering_levels_.find(abstract_id);
        if (abstract_levels_iterator == abstract_numbering_levels_.end()) {
            continue;
        }

        std::array<NumberingLevel, 9> resolved_levels = abstract_levels_iterator->second;

        // Áp dụng các ghi đè cấp độ w:lvlOverride và w:startOverride nếu có
        for (pugi::xml_node level_override_node = number_node.child("w:lvlOverride");
             level_override_node;
             level_override_node = level_override_node.next_sibling("w:lvlOverride")) {
            const int override_level_index = level_override_node.attribute("w:ilvl").as_int(-1);
            if (override_level_index < 0 || override_level_index >= 9) {
                continue;
            }

            NumberingLevel& target_level = resolved_levels[static_cast<std::size_t>(override_level_index)];
            pugi::xml_node overridden_level_node = level_override_node.child("w:lvl");
            if (overridden_level_node) {
                parseSingleNumberingLevelNode(overridden_level_node, target_level);
            }

            pugi::xml_node start_override_node = level_override_node.child("w:startOverride");
            if (start_override_node && start_override_node.attribute("w:val")) {
                target_level.start_value = start_override_node.attribute("w:val").as_int(target_level.start_value);
            }
        }

        effective_numbering_levels_[numbering_id] = resolved_levels;

        // Ghi nhận ánh xạ từ w:pStyle khai báo bên trong w:lvl sang (numbering_id, level_index)
        for (int level_index = 0; level_index < 9; ++level_index) {
            const std::string& bound_style_id =
                resolved_levels[static_cast<std::size_t>(level_index)].paragraph_style_id;
            if (!bound_style_id.empty() &&
                style_id_to_numbering_binding_.find(bound_style_id) == style_id_to_numbering_binding_.end()) {
                style_id_to_numbering_binding_[bound_style_id] = std::make_pair(numbering_id, level_index);
            }
        }
    }
}

const NumberingLevel* NumberingDefinition::getLevel(int numbering_id, int level_index) const {
    if (level_index < 0 || level_index >= 9) {
        return nullptr;
    }
    const auto effective_iterator = effective_numbering_levels_.find(numbering_id);
    if (effective_iterator != effective_numbering_levels_.end()) {
        return &effective_iterator->second[static_cast<std::size_t>(level_index)];
    }
    const auto numbering_iterator = numbering_id_to_abstract_id_.find(numbering_id);
    if (numbering_iterator == numbering_id_to_abstract_id_.end()) {
        return nullptr;
    }
    const auto abstract_iterator = abstract_numbering_levels_.find(numbering_iterator->second);
    if (abstract_iterator == abstract_numbering_levels_.end()) {
        return nullptr;
    }
    return &abstract_iterator->second[static_cast<std::size_t>(level_index)];
}

bool NumberingDefinition::findNumberingBindingForParagraphStyle(
    const std::string& paragraph_style_id,
    int& out_numbering_id,
    int& out_level_index
) const {
    if (paragraph_style_id.empty()) {
        return false;
    }
    const auto binding_iterator = style_id_to_numbering_binding_.find(paragraph_style_id);
    if (binding_iterator == style_id_to_numbering_binding_.end()) {
        return false;
    }
    out_numbering_id = binding_iterator->second.first;
    out_level_index = binding_iterator->second.second;
    return true;
}

// ============================================================
// ListNumberingCounters
// ============================================================
int ListNumberingCounters::get(int numbering_id, int level_index) const {
    const auto counter_iterator = counters_.find(numbering_id);
    if (counter_iterator == counters_.end()) {
        return 0;
    }
    if (level_index < 0 || level_index >= 9) {
        return 0;
    }
    const std::size_t target_index = static_cast<std::size_t>(level_index);
    if (!counter_iterator->second.is_initialized[target_index]) {
        return 0;
    }
    return counter_iterator->second.values[target_index];
}

bool ListNumberingCounters::isInitialized(int numbering_id, int level_index) const {
    const auto counter_iterator = counters_.find(numbering_id);
    if (counter_iterator == counters_.end()) {
        return false;
    }
    if (level_index < 0 || level_index >= 9) {
        return false;
    }
    return counter_iterator->second.is_initialized[static_cast<std::size_t>(level_index)];
}

void ListNumberingCounters::advance(int numbering_id, int level_index, int start_value) {
    if (level_index < 0 || level_index >= 9) {
        return;
    }
    NumberingCounterState& state = counters_[numbering_id];
    const std::size_t target_index = static_cast<std::size_t>(level_index);

    for (std::size_t ancestor_index = 0; ancestor_index < target_index; ++ancestor_index) {
        if (!state.is_initialized[ancestor_index]) {
            state.values[ancestor_index] = 1;
            state.is_initialized[ancestor_index] = true;
        }
    }

    if (!state.is_initialized[target_index]) {
        state.values[target_index] = start_value;
        state.is_initialized[target_index] = true;
    } else {
        state.values[target_index] += 1;
    }

    for (std::size_t deeper_level_index = target_index + 1; deeper_level_index < 9; ++deeper_level_index) {
        state.values[deeper_level_index] = 0;
        state.is_initialized[deeper_level_index] = false;
    }
}

void ListNumberingCounters::advanceWithDefinition(
    int numbering_id,
    int level_index,
    const NumberingDefinition& definition
) {
    if (level_index < 0 || level_index >= 9) {
        return;
    }
    NumberingCounterState& state = counters_[numbering_id];
    const std::size_t target_index = static_cast<std::size_t>(level_index);

    // Nếu cấp con chạy trước khi các cấp cha từng được khởi tạo, khởi tạo cấp cha theo đúng start_value của cấp đó
    for (int ancestor_level_index = 0; ancestor_level_index < level_index; ++ancestor_level_index) {
        const std::size_t ancestor_index = static_cast<std::size_t>(ancestor_level_index);
        if (!state.is_initialized[ancestor_index]) {
            const NumberingLevel* ancestor_level = definition.getLevel(numbering_id, ancestor_level_index);
            state.values[ancestor_index] = (ancestor_level != nullptr) ? ancestor_level->start_value : 1;
            state.is_initialized[ancestor_index] = true;
        }
    }

    const NumberingLevel* target_level = definition.getLevel(numbering_id, level_index);
    const int target_start_value = (target_level != nullptr) ? target_level->start_value : 1;
    if (!state.is_initialized[target_index]) {
        state.values[target_index] = target_start_value;
        state.is_initialized[target_index] = true;
    } else {
        state.values[target_index] += 1;
    }

    // Đặt lại bộ đếm các cấp sâu hơn theo quy tắc w:lvlRestart
    for (int deeper_level_index = level_index + 1; deeper_level_index < 9; ++deeper_level_index) {
        const NumberingLevel* deeper_level = definition.getLevel(numbering_id, deeper_level_index);
        const int restart_rule = (deeper_level != nullptr) ? deeper_level->restart_after_level : -1;
        const bool should_restart =
            (restart_rule < 0) ||
            (restart_rule > 0 && level_index <= (restart_rule - 1));
        if (should_restart) {
            const std::size_t deeper_index = static_cast<std::size_t>(deeper_level_index);
            state.values[deeper_index] = 0;
            state.is_initialized[deeper_index] = false;
        }
    }
}

// ============================================================
// StylesDefinition
// ============================================================
void StylesDefinition::load(const std::string& styles_xml_content, const std::string& theme_xml_content) {
    theme_fonts_.load(theme_xml_content);
    default_paragraph_style_id_.clear();
    default_table_style_id_.clear();
    default_run_properties_node_ = pugi::xml_node();
    default_paragraph_properties_node_ = pugi::xml_node();
    styles_.clear();

    if (styles_xml_content.empty()) {
        return;
    }
    if (!styles_document_.load_string(styles_xml_content.c_str())) {
        return;
    }

    pugi::xml_node styles_node = styles_document_.child("w:styles");
    if (!styles_node) {
        return;
    }

    pugi::xml_node defaults_node = styles_node.child("w:docDefaults");
    if (defaults_node) {
        default_run_properties_node_ = defaults_node.child("w:rPrDefault").child("w:rPr");
        default_paragraph_properties_node_ = defaults_node.child("w:pPrDefault").child("w:pPr");
    }

    for (pugi::xml_node style_node = styles_node.child("w:style");
         style_node;
         style_node = style_node.next_sibling("w:style")) {
        StyleDefinition definition;
        definition.style_id = style_node.attribute("w:styleId").as_string();
        definition.style_type = style_node.attribute("w:type").as_string();

        pugi::xml_node style_name_node = style_node.child("w:name");
        if (!style_name_node) {
            for (pugi::xml_node child_node = style_node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                if (extractXmlLocalName(child_node.name()) == "name") {
                    style_name_node = child_node;
                    break;
                }
            }
        }
        if (style_name_node) {
            pugi::xml_attribute style_name_value_attribute = style_name_node.attribute("w:val");
            if (!style_name_value_attribute) {
                style_name_value_attribute = style_name_node.attribute("val");
            }
            if (style_name_value_attribute) {
                definition.style_name = style_name_value_attribute.as_string();
            }
        }

        pugi::xml_node based_on_node = style_node.child("w:basedOn");
        if (based_on_node) {
            definition.based_on = based_on_node.attribute("w:val").as_string();
        }
        definition.paragraph_properties_node = style_node.child("w:pPr");
        definition.run_properties_node = style_node.child("w:rPr");
        definition.table_properties_node = style_node.child("w:tblPr");
        definition.table_cell_properties_node = style_node.child("w:tcPr");

        if (definition.style_type == "paragraph" &&
            isDefaultStyleAttributeEnabled(style_node.attribute("w:default")) &&
            default_paragraph_style_id_.empty()) {
            default_paragraph_style_id_ = definition.style_id;
        }

        if (definition.style_type == "table" &&
            isDefaultStyleAttributeEnabled(style_node.attribute("w:default")) &&
            default_table_style_id_.empty()) {
            default_table_style_id_ = definition.style_id;
        }

        if (!definition.style_id.empty()) {
            styles_[definition.style_id] = definition;
        }
    }

    if (default_paragraph_style_id_.empty() && styles_.find("Normal") != styles_.end()) {
        default_paragraph_style_id_ = "Normal";
    }

    if (default_table_style_id_.empty() && styles_.find("TableNormal") != styles_.end()) {
        default_table_style_id_ = "TableNormal";
    }
}

const ThemeFonts& StylesDefinition::themeFonts() const {
    return theme_fonts_;
}

std::string StylesDefinition::resolveEffectiveParagraphStyleId(const std::string& requested_style_id) const {
    if (!requested_style_id.empty()) {
        return requested_style_id;
    }
    return default_paragraph_style_id_;
}

std::string StylesDefinition::resolveEffectiveTableStyleId(const std::string& requested_style_id) const {
    if (!requested_style_id.empty()) {
        return requested_style_id;
    }
    return default_table_style_id_;
}

bool StylesDefinition::isCharacterStyleOrAncestorNamed(
    const std::string& style_id,
    const std::string& target_lowercase_name
) const {
    if (style_id.empty()) {
        return false;
    }

    std::string current_style_id = style_id;
    std::set<std::string> visited_styles;
    while (!current_style_id.empty()) {
        if (!visited_styles.insert(current_style_id).second) {
            break;
        }
        if (convertAsciiToLowercase(current_style_id) == target_lowercase_name) {
            return true;
        }
        const auto style_iterator = styles_.find(current_style_id);
        if (style_iterator == styles_.end()) {
            break;
        }
        if (convertAsciiToLowercase(style_iterator->second.style_name) == target_lowercase_name) {
            return true;
        }
        current_style_id = style_iterator->second.based_on;
    }
    return false;
}

bool StylesDefinition::isParagraphStyleOrAncestorToc(const std::string& style_id) const {
    std::string current_style_id = resolveEffectiveParagraphStyleId(style_id);
    std::set<std::string> visited_styles;
    while (!current_style_id.empty()) {
        if (!visited_styles.insert(current_style_id).second) {
            break;
        }
        const std::string lowercase_style_id = convertAsciiToLowercase(current_style_id);
        if (lowercase_style_id.rfind("toc", 0) == 0) {
            return true;
        }
        const auto style_iterator = styles_.find(current_style_id);
        if (style_iterator == styles_.end()) {
            break;
        }
        const std::string lowercase_style_name =
            convertAsciiToLowercase(style_iterator->second.style_name);
        if (lowercase_style_name == "toc" || lowercase_style_name.rfind("toc ", 0) == 0) {
            return true;
        }
        current_style_id = style_iterator->second.based_on;
    }
    return false;
}

std::vector<StyleDefinition> StylesDefinition::collectTableStyleInheritanceChain(
    const std::string& requested_style_id
) const {
    const std::string effective_table_style_id = resolveEffectiveTableStyleId(requested_style_id);
    const std::vector<StyleDefinition> derived_to_base_chain = collectStyleChain(effective_table_style_id);

    std::vector<StyleDefinition> base_to_derived_chain;
    base_to_derived_chain.reserve(derived_to_base_chain.size());
    bool is_default_table_style_included = false;
    std::set<std::string> included_style_identifiers;
    for (auto reverse_iterator = derived_to_base_chain.rbegin();
         reverse_iterator != derived_to_base_chain.rend();
         ++reverse_iterator) {
        if (reverse_iterator->style_type.empty() || reverse_iterator->style_type == "table") {
            if (!default_table_style_id_.empty() &&
                reverse_iterator->style_id == default_table_style_id_) {
                is_default_table_style_included = true;
            }
            included_style_identifiers.insert(reverse_iterator->style_id);
            base_to_derived_chain.push_back(*reverse_iterator);
        }
    }

    if (!default_table_style_id_.empty() && !is_default_table_style_included) {
        const std::vector<StyleDefinition> default_derived_to_base_chain =
            collectStyleChain(default_table_style_id_);
        std::vector<StyleDefinition> default_root_chain;
        default_root_chain.reserve(default_derived_to_base_chain.size());
        for (auto reverse_iterator = default_derived_to_base_chain.rbegin();
             reverse_iterator != default_derived_to_base_chain.rend();
             ++reverse_iterator) {
            if ((reverse_iterator->style_type.empty() || reverse_iterator->style_type == "table") &&
                included_style_identifiers.find(reverse_iterator->style_id) == included_style_identifiers.end()) {
                default_root_chain.push_back(*reverse_iterator);
            }
        }
        if (!default_root_chain.empty()) {
            base_to_derived_chain.insert(
                base_to_derived_chain.begin(),
                default_root_chain.begin(),
                default_root_chain.end()
            );
        }
    }

    return base_to_derived_chain;
}

void StylesDefinition::resolveEffectiveNumberingProperties(
    const std::string& paragraph_style_id,
    int& out_numbering_id,
    int& out_level_index
) const {
    extractNumberingPropertiesFromParagraphPropertiesNode(
        default_paragraph_properties_node_,
        out_numbering_id,
        out_level_index
    );

    const std::string effective_style_id = resolveEffectiveParagraphStyleId(paragraph_style_id);
    const std::vector<StyleDefinition> style_chain = collectStyleChain(effective_style_id);
    for (auto reverse_iterator = style_chain.rbegin();
         reverse_iterator != style_chain.rend();
         ++reverse_iterator) {
        extractNumberingPropertiesFromParagraphPropertiesNode(
            reverse_iterator->paragraph_properties_node,
            out_numbering_id,
            out_level_index
        );
    }
}

void StylesDefinition::applyParagraphStyleBase(
    CoreLogic::ParagraphFormat& format,
    const std::string& paragraph_style_id
) const {
    format.widow_orphan_control = true;

    if (default_paragraph_properties_node_) {
        parseParagraphPropertiesInto(default_paragraph_properties_node_, format);
    }

    const std::string effective_style_id = resolveEffectiveParagraphStyleId(paragraph_style_id);
    const std::vector<StyleDefinition> style_chain = collectStyleChain(effective_style_id);
    for (auto reverse_iterator = style_chain.rbegin(); reverse_iterator != style_chain.rend(); ++reverse_iterator) {
        parseParagraphPropertiesInto(reverse_iterator->paragraph_properties_node, format);
    }
}

void StylesDefinition::applyRunDefaults(
    CoreLogic::InputTextRun& run,
    const std::string& paragraph_style_id
) const {
    if (default_run_properties_node_) {
        parseRunProperties(default_run_properties_node_, run, theme_fonts_);
    }

    const std::string effective_style_id = resolveEffectiveParagraphStyleId(paragraph_style_id);
    const std::vector<StyleDefinition> style_chain = collectStyleChain(effective_style_id);
    for (auto reverse_iterator = style_chain.rbegin(); reverse_iterator != style_chain.rend(); ++reverse_iterator) {
        parseRunProperties(reverse_iterator->run_properties_node, run, theme_fonts_);
    }
}

void StylesDefinition::applyCharacterStyleBase(
    CoreLogic::InputTextRun& run,
    const std::string& character_style_id
) const {
    const std::vector<StyleDefinition> style_chain = collectStyleChain(character_style_id);
    for (auto reverse_iterator = style_chain.rbegin(); reverse_iterator != style_chain.rend(); ++reverse_iterator) {
        parseRunProperties(reverse_iterator->run_properties_node, run, theme_fonts_);
    }
}

std::vector<StyleDefinition> StylesDefinition::collectStyleChain(const std::string& style_id) const {
    std::vector<StyleDefinition> style_chain;
    std::string current_style_id = style_id;
    std::set<std::string> visited_styles;

    while (!current_style_id.empty()) {
        if (!visited_styles.insert(current_style_id).second) {
            break;
        }
        const auto style_iterator = styles_.find(current_style_id);
        if (style_iterator == styles_.end()) {
            break;
        }
        style_chain.push_back(style_iterator->second);
        current_style_id = style_iterator->second.based_on;
    }
    return style_chain;
}

std::string read_text_file_from_context(
    const DocxPackageContext& package_context,
    const std::filesystem::path& file_path
) {
    // 1. Tra cứu trực tiếp theo chuỗi đường dẫn chuẩn hóa
    const std::string direct_path_string = file_path.generic_string();
    std::string cached_content = package_context.findFile(direct_path_string);
    if (!cached_content.empty()) {
        return cached_content;
    }

    // 2. Chuẩn hóa đường dẫn tương đối theo thư mục gốc gói DOCX
    std::error_code filesystem_error;
    const std::filesystem::path relative_path =
        std::filesystem::relative(file_path, package_context.package_root_directory, filesystem_error);
    if (!filesystem_error && !relative_path.empty()) {
        std::string relative_path_string = relative_path.generic_string();
        if (relative_path_string.rfind("./", 0) == 0) {
            relative_path_string = relative_path_string.substr(2);
        }
        cached_content = package_context.findFile(relative_path_string);
        if (!cached_content.empty()) {
            return cached_content;
        }
    }

    // 3. Dự phòng đọc trực tiếp từ đĩa
    if (std::filesystem::exists(file_path, filesystem_error)) {
        std::ifstream input_file_stream(file_path, std::ios::binary);
        if (input_file_stream.is_open()) {
            return std::string(
                (std::istreambuf_iterator<char>(input_file_stream)),
                std::istreambuf_iterator<char>()
            );
        }
    }

    return "";
}

} // namespace internal
} // namespace DocumentReaders