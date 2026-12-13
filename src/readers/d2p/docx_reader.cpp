#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <miniz.h>
#include <pugixml.hpp>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include "readers/d2p/DocxReader.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_settings.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_tables.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

namespace {

    constexpr mz_uint MAXIMUM_ALLOWED_ARCHIVE_ENTRY_COUNT = 10000U;
    constexpr std::uint64_t MAXIMUM_SINGLE_ENTRY_UNCOMPRESSED_BYTES = 256ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MAXIMUM_TOTAL_UNCOMPRESSED_BYTES = 512ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MINIMUM_BYTES_FOR_COMPRESSION_RATIO_CHECK = 10ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MAXIMUM_ALLOWED_COMPRESSION_RATIO = 100ULL;

    std::uint64_t get_current_process_identifier() {
#ifdef _WIN32
        return static_cast<std::uint64_t>(_getpid());
#else
        return static_cast<std::uint64_t>(getpid());
#endif
    }

    std::filesystem::path allocate_unique_temporary_media_directory(
        const std::filesystem::path& fallback_parent_directory
    ) {
        static std::atomic<std::uint64_t> invocation_sequence_counter{ 0 };

        std::error_code temporary_directory_error;
        std::filesystem::path base_temporary_directory =
            std::filesystem::temp_directory_path(temporary_directory_error);
        if (temporary_directory_error || base_temporary_directory.empty()) {
            base_temporary_directory = fallback_parent_directory;
        }

        const std::uint64_t process_identifier = get_current_process_identifier();
        for (int attempt_index = 0; attempt_index < 64; ++attempt_index) {
            const std::uint64_t sequence_number =
                invocation_sequence_counter.fetch_add(1, std::memory_order_relaxed);
            const auto steady_now = std::chrono::steady_clock::now().time_since_epoch();
            const std::uint64_t timestamp_nanoseconds = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(steady_now).count()
            );

            const std::string directory_name =
                "d2p_media_" + std::to_string(process_identifier)
                + "_" + std::to_string(timestamp_nanoseconds)
                + "_" + std::to_string(sequence_number);
            const std::filesystem::path candidate_directory =
                base_temporary_directory / directory_name;

            std::error_code create_directory_error;
            if (std::filesystem::create_directory(candidate_directory, create_directory_error)) {
                return candidate_directory;
            }
        }

        return {};
    }

    bool is_path_within_base_directory(
        const std::filesystem::path& base_directory_path,
        const std::filesystem::path& candidate_file_path
    ) {
        const std::filesystem::path normalized_base_path = base_directory_path.lexically_normal();
        const std::filesystem::path normalized_candidate_path = candidate_file_path.lexically_normal();

        auto base_iterator = normalized_base_path.begin();
        auto candidate_iterator = normalized_candidate_path.begin();

        while (base_iterator != normalized_base_path.end()) {
            if (base_iterator->empty() || *base_iterator == ".") {
                ++base_iterator;
                continue;
            }
            if (candidate_iterator == normalized_candidate_path.end()) {
                return false;
            }
            if (*base_iterator != *candidate_iterator) {
                return false;
            }
            ++base_iterator;
            ++candidate_iterator;
        }

        return candidate_iterator != normalized_candidate_path.end();
    }

    bool try_resolve_safe_archive_entry_path(
        const std::filesystem::path& output_directory_path,
        const std::string& raw_archive_entry_name,
        std::filesystem::path& out_resolved_file_path
    ) {
        if (raw_archive_entry_name.empty()) {
            return false;
        }
        if (raw_archive_entry_name.find('\0') != std::string::npos) {
            return false;
        }

        std::string normalized_slash_entry_name = raw_archive_entry_name;
        for (char& character : normalized_slash_entry_name) {
            if (character == '\\') {
                character = '/';
            }
        }

        if (normalized_slash_entry_name.front() == '/') {
            return false;
        }

        std::size_t segment_start_index = 0;
        while (segment_start_index <= normalized_slash_entry_name.size()) {
            const std::size_t next_slash_index =
                normalized_slash_entry_name.find('/', segment_start_index);
            const std::string segment = (next_slash_index == std::string::npos)
                ? normalized_slash_entry_name.substr(segment_start_index)
                : normalized_slash_entry_name.substr(
                      segment_start_index,
                      next_slash_index - segment_start_index
                  );

            if (segment == ".." || segment.find(':') != std::string::npos) {
                return false;
            }

            if (next_slash_index == std::string::npos) {
                break;
            }
            segment_start_index = next_slash_index + 1;
        }

        const std::filesystem::path relative_entry_path =
            std::filesystem::u8path(normalized_slash_entry_name).lexically_normal();
        if (relative_entry_path.empty() ||
            relative_entry_path == "." ||
            relative_entry_path.is_absolute()) {
            return false;
        }

        const std::filesystem::path first_component = *relative_entry_path.begin();
        if (first_component == "..") {
            return false;
        }

        const std::filesystem::path resolved_candidate_path =
            (output_directory_path / relative_entry_path).lexically_normal();
        if (!is_path_within_base_directory(output_directory_path, resolved_candidate_path)) {
            return false;
        }

        out_resolved_file_path = resolved_candidate_path;
        return true;
    }

    void remove_directory_quietly(const std::filesystem::path& directory_path) {
        if (directory_path.empty()) {
            return;
        }
        std::error_code remove_error;
        if (std::filesystem::exists(directory_path, remove_error)) {
            std::filesystem::remove_all(directory_path, remove_error);
        }
    }

    struct PackageRelationshipEntry {
        std::string identifier;
        std::string relationship_type;
        std::string target_path;
        std::string target_mode;
    };

    bool hasRelationshipTypeSuffix(
        const std::string& relationship_type,
        const std::string& expected_suffix
    ) {
        const std::string lowercase_type = convertAsciiToLowercase(relationship_type);
        const std::string lowercase_suffix = convertAsciiToLowercase(expected_suffix);
        if (lowercase_type.size() < lowercase_suffix.size()) {
            return false;
        }
        return lowercase_type.compare(
            lowercase_type.size() - lowercase_suffix.size(),
            lowercase_suffix.size(),
            lowercase_suffix
        ) == 0;
    }

    std::vector<PackageRelationshipEntry> parseRelationshipEntries(
        const std::string& relationship_xml_content
    ) {
        std::vector<PackageRelationshipEntry> parsed_entries;
        if (relationship_xml_content.empty()) {
            return parsed_entries;
        }

        pugi::xml_document xml_document;
        if (!xml_document.load_string(relationship_xml_content.c_str())) {
            return parsed_entries;
        }

        pugi::xml_node relationships_node = xml_document.child("Relationships");
        if (!relationships_node) {
            for (pugi::xml_node child_node = xml_document.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                const std::string node_name = child_node.name();
                if (node_name.find("Relationships") != std::string::npos ||
                    node_name.find("relationships") != std::string::npos) {
                    relationships_node = child_node;
                    break;
                }
            }
        }
        if (!relationships_node) {
            relationships_node = xml_document.first_child();
        }

        for (pugi::xml_node current_node = relationships_node.first_child();
             current_node;
             current_node = current_node.next_sibling()) {
            PackageRelationshipEntry entry;
            for (pugi::xml_attribute attribute : current_node.attributes()) {
                const std::string attribute_name = attribute.name();
                const std::size_t colon_position = attribute_name.find(':');
                const std::string local_attribute_name = convertAsciiToLowercase(
                    (colon_position != std::string::npos)
                        ? attribute_name.substr(colon_position + 1)
                        : attribute_name
                );
                if (local_attribute_name == "id") {
                    entry.identifier = attribute.value();
                } else if (local_attribute_name == "type") {
                    entry.relationship_type = attribute.value();
                } else if (local_attribute_name == "target") {
                    entry.target_path = attribute.value();
                } else if (local_attribute_name == "targetmode") {
                    entry.target_mode = attribute.value();
                }
            }
            if (!entry.identifier.empty() && !entry.target_path.empty()) {
                parsed_entries.push_back(std::move(entry));
            }
        }
        return parsed_entries;
    }

} // namespace

std::map<std::string, std::string> parseRelationshipMap(const std::string& relationship_xml_content) {
    std::map<std::string, std::string> result_map;
    for (const PackageRelationshipEntry& entry : parseRelationshipEntries(relationship_xml_content)) {
        result_map[entry.identifier] = entry.target_path;
    }
    return result_map;
}

std::filesystem::path resolveRelationshipTargetPath(
    const std::filesystem::path& package_root_directory,
    const std::filesystem::path& content_directory,
    const std::string& target_path
) {
    if (target_path.empty()) {
        return {};
    }
    const std::filesystem::path normalized_target(target_path);
    if (target_path.rfind("/", 0) == 0) {
        return (package_root_directory / target_path.substr(1)).lexically_normal();
    }
    if (target_path.rfind("word/", 0) == 0 || target_path.rfind("word\\", 0) == 0) {
        return (package_root_directory / normalized_target).lexically_normal();
    }
    return (content_directory / normalized_target).lexically_normal();
}

static std::string findRelationshipTarget(
    const std::map<std::string, std::string>& relationship_map,
    const std::string& relationship_id
) {
    if (relationship_id.empty()) {
        return "";
    }
    const auto exact_iterator = relationship_map.find(relationship_id);
    if (exact_iterator != relationship_map.end()) {
        return exact_iterator->second;
    }

    const std::string lowercase_relationship_id = convertAsciiToLowercase(relationship_id);
    for (const auto& [entry_key, entry_target] : relationship_map) {
        if (convertAsciiToLowercase(entry_key) == lowercase_relationship_id) {
            return entry_target;
        }
    }
    return "";
}

static std::string buildRelationshipFilePathForPart(const std::string& part_path) {
    const std::size_t last_slash_position = part_path.find_last_of("/\\");
    if (last_slash_position == std::string::npos) {
        return "_rels/" + part_path + ".rels";
    }
    return part_path.substr(0, last_slash_position) + "/_rels/" + part_path.substr(last_slash_position + 1) + ".rels";
}

static std::string resolvePrimaryDocumentPart(
    const DocxPackageContext& package_context,
    std::string& out_resolved_part_path,
    std::string& out_resolution_source
) {
    std::string resolved_content;
    std::string root_relationships_xml;
    if (package_context.tryFindExactFile("_rels/.rels", root_relationships_xml)) {
        const std::vector<PackageRelationshipEntry> root_relationships =
            parseRelationshipEntries(root_relationships_xml);
        for (const PackageRelationshipEntry& entry : root_relationships) {
            if (convertAsciiToLowercase(entry.target_mode) == "external") {
                continue;
            }
            if (!hasRelationshipTypeSuffix(entry.relationship_type, "/officeDocument")) {
                continue;
            }
            const std::filesystem::path candidate_disk_path = resolveRelationshipTargetPath(
                package_context.package_root_directory,
                package_context.package_root_directory,
                entry.target_path
            );
            const std::string candidate_relative_path = convertDiskPathToPackageRelative(
                package_context.package_root_directory,
                candidate_disk_path
            );
            if (candidate_relative_path.empty() || containsGlossaryDirectorySegment(candidate_relative_path)) {
                continue;
            }
            if (package_context.tryFindExactFile(candidate_relative_path, resolved_content, &out_resolved_part_path)) {
                out_resolution_source = "_rels/.rels(/officeDocument)";
                return resolved_content;
            }
        }
    }

    if (package_context.tryFindExactFile("word/document.xml", resolved_content, &out_resolved_part_path)) {
        out_resolution_source = "default_path(word/document.xml)";
        return resolved_content;
    }

    if (package_context.tryFindFile("document.xml", resolved_content, &out_resolved_part_path)) {
        out_resolution_source = "fallback_suffix(document.xml)";
        return resolved_content;
    }

    out_resolved_part_path.clear();
    out_resolution_source.clear();
    return "";
}

static std::string resolveMainDocumentRelationshipsPart(
    const DocxPackageContext& package_context,
    const std::string& resolved_document_part_path,
    std::string& out_resolved_relationships_path,
    std::string& out_resolution_source
) {
    std::string resolved_content;
    if (!resolved_document_part_path.empty()) {
        const std::string expected_relationships_path =
            buildRelationshipFilePathForPart(resolved_document_part_path);
        if (!containsGlossaryDirectorySegment(expected_relationships_path) &&
            package_context.tryFindExactFile(
                expected_relationships_path,
                resolved_content,
                &out_resolved_relationships_path
            )) {
            out_resolution_source = "document_part_rels";
            return resolved_content;
        }
    }

    if (package_context.tryFindExactFile(
            "word/_rels/document.xml.rels",
            resolved_content,
            &out_resolved_relationships_path
        )) {
        out_resolution_source = "default_path(word/_rels/document.xml.rels)";
        return resolved_content;
    }

    if (package_context.tryFindFile(
            "document.xml.rels",
            resolved_content,
            &out_resolved_relationships_path
        )) {
        out_resolution_source = "fallback_suffix(document.xml.rels)";
        return resolved_content;
    }

    out_resolved_relationships_path.clear();
    out_resolution_source.clear();
    return "";
}

static std::string resolveMainDocumentDependentPart(
    const DocxPackageContext& package_context,
    const std::vector<PackageRelationshipEntry>& document_relationships,
    const std::string& relationship_type_suffix,
    const std::string& default_content_relative_path,
    const std::string& fallback_file_name,
    std::string& out_resolved_part_path,
    std::string& out_resolution_source
) {
    std::string resolved_content;
    for (const PackageRelationshipEntry& entry : document_relationships) {
        if (convertAsciiToLowercase(entry.target_mode) == "external") {
            continue;
        }
        if (!hasRelationshipTypeSuffix(entry.relationship_type, relationship_type_suffix)) {
            continue;
        }
        const std::filesystem::path candidate_disk_path = resolveRelationshipTargetPath(
            package_context.package_root_directory,
            package_context.content_directory,
            entry.target_path
        );
        const std::string candidate_relative_path = convertDiskPathToPackageRelative(
            package_context.package_root_directory,
            candidate_disk_path
        );
        if (candidate_relative_path.empty() || containsGlossaryDirectorySegment(candidate_relative_path)) {
            continue;
        }
        if (package_context.tryFindExactFile(candidate_relative_path, resolved_content, &out_resolved_part_path)) {
            out_resolution_source = "document.xml.rels(" + relationship_type_suffix + ")";
            return resolved_content;
        }
    }

    if (!package_context.content_directory.empty() && !default_content_relative_path.empty()) {
        const std::filesystem::path default_disk_path =
            (package_context.content_directory / default_content_relative_path).lexically_normal();
        const std::string default_package_relative_path = convertDiskPathToPackageRelative(
            package_context.package_root_directory,
            default_disk_path
        );
        if (!default_package_relative_path.empty() &&
            !containsGlossaryDirectorySegment(default_package_relative_path) &&
            package_context.tryFindExactFile(
                default_package_relative_path,
                resolved_content,
                &out_resolved_part_path
            )) {
            out_resolution_source = "content_directory(" + default_package_relative_path + ")";
            return resolved_content;
        }
    }

    if (!fallback_file_name.empty() &&
        package_context.tryFindFile(fallback_file_name, resolved_content, &out_resolved_part_path)) {
        out_resolution_source = "fallback_suffix(" + fallback_file_name + ")";
        return resolved_content;
    }

    out_resolved_part_path.clear();
    out_resolution_source.clear();
    return "";
}

static void collectAllSectionNodes(pugi::xml_node node, std::vector<pugi::xml_node>& section_nodes) {
    if (!node) {
        return;
    }

    const std::string node_name = node.name();
    const std::size_t colon_position = node_name.find(':');
    const std::string local_name =
        (colon_position != std::string::npos) ? node_name.substr(colon_position + 1) : node_name;

    if (local_name == "sectPr") {
        section_nodes.push_back(node);
        return;
    }

    for (pugi::xml_node child_node = node.first_child();
         child_node;
         child_node = child_node.next_sibling()) {
        collectAllSectionNodes(child_node, section_nodes);
    }
}

} // namespace internal

CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& docx_file_path) {
    using namespace internal;
    DocumentDataInput document_data_output;

    std::ifstream input_file_stream(docx_file_path, std::ios::binary | std::ios::ate);
    if (!input_file_stream.is_open()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "open", docx_file_path.generic_string(), "" },
            "Unable to open the DOCX file for reading into memory."
        );
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    const std::streamsize file_size = input_file_stream.tellg();
    if (file_size <= 0) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "read", docx_file_path.generic_string(), "" },
            "The DOCX file is empty or its size could not be read."
        );
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }
    input_file_stream.seekg(0, std::ios::beg);

    std::vector<char> file_buffer(static_cast<std::size_t>(file_size));
    if (input_file_stream.read(file_buffer.data(), file_size).fail()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "read", docx_file_path.generic_string(), "" },
            "Unable to load the DOCX file data into memory."
        );
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    mz_zip_archive zip_archive_data;
    std::memset(&zip_archive_data, 0, sizeof(zip_archive_data));
    if (!mz_zip_reader_init_mem(&zip_archive_data, file_buffer.data(), static_cast<std::size_t>(file_size), 0)) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "zip", docx_file_path.generic_string(), "" },
            "Failed to initialize the in-memory ZIP reader."
        );
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    const mz_uint number_of_files = mz_zip_reader_get_num_files(&zip_archive_data);
    if (number_of_files > MAXIMUM_ALLOWED_ARCHIVE_ENTRY_COUNT) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "security", docx_file_path.generic_string(), "" },
            "The number of entries in the DOCX package exceeds the safety limit."
        );
        mz_zip_reader_end(&zip_archive_data);
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    const std::filesystem::path temporary_image_directory =
        allocate_unique_temporary_media_directory(docx_file_path.parent_path());
    if (temporary_image_directory.empty()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "extract", docx_file_path.generic_string(), "" },
            "Unable to create an isolated temporary directory for media resources."
        );
        mz_zip_reader_end(&zip_archive_data);
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    DocxPackageContext package_context;
    package_context.package_root_directory = temporary_image_directory;
    package_context.content_directory = temporary_image_directory / "word";

    std::uint64_t accumulated_uncompressed_bytes = 0;
    bool has_extracted_any_media_file = false;

    for (mz_uint file_index = 0; file_index < number_of_files; ++file_index) {
        mz_zip_archive_file_stat file_statistics;
        if (!mz_zip_reader_file_stat(&zip_archive_data, file_index, &file_statistics)) {
            continue;
        }
        if (mz_zip_reader_is_file_a_directory(&zip_archive_data, file_index) != 0) {
            continue;
        }

        const std::string internal_file_name = file_statistics.m_filename;
        std::filesystem::path safe_disk_entry_path;
        if (!try_resolve_safe_archive_entry_path(
                temporary_image_directory,
                internal_file_name,
                safe_disk_entry_path
            )) {
            diagnostics.report(
                ReaderDiagnosticLevel::Error,
                { "DocxReader", "security", docx_file_path.generic_string(), internal_file_name },
                "Rejected an unsafe path inside the DOCX package (Zip Slip)."
            );
            mz_zip_reader_end(&zip_archive_data);
            remove_directory_quietly(temporary_image_directory);
            document_data_output.extension_attributes["reader_has_fatal_error"] = true;
            return document_data_output;
        }

        const std::uint64_t entry_uncompressed_bytes =
            static_cast<std::uint64_t>(file_statistics.m_uncomp_size);
        const std::uint64_t entry_compressed_bytes =
            static_cast<std::uint64_t>(file_statistics.m_comp_size);

        const bool exceeds_single_entry_limit =
            entry_uncompressed_bytes > MAXIMUM_SINGLE_ENTRY_UNCOMPRESSED_BYTES;
        const bool exceeds_total_archive_limit =
            (MAXIMUM_TOTAL_UNCOMPRESSED_BYTES - accumulated_uncompressed_bytes) < entry_uncompressed_bytes;
        const bool exceeds_compression_ratio_limit =
            (entry_uncompressed_bytes > MINIMUM_BYTES_FOR_COMPRESSION_RATIO_CHECK) &&
            (entry_compressed_bytes == 0 ||
             (entry_uncompressed_bytes / entry_compressed_bytes) > MAXIMUM_ALLOWED_COMPRESSION_RATIO);

        if (exceeds_single_entry_limit || exceeds_total_archive_limit || exceeds_compression_ratio_limit) {
            diagnostics.report(
                ReaderDiagnosticLevel::Error,
                { "DocxReader", "security", docx_file_path.generic_string(), internal_file_name },
                "The uncompressed DOCX package size exceeds the safety limit (possible ZIP bomb)."
            );
            mz_zip_reader_end(&zip_archive_data);
            remove_directory_quietly(temporary_image_directory);
            document_data_output.extension_attributes["reader_has_fatal_error"] = true;
            return document_data_output;
        }

        accumulated_uncompressed_bytes += entry_uncompressed_bytes;

        std::size_t uncompressed_data_size = 0;
        void* extracted_data_buffer =
            mz_zip_reader_extract_to_heap(&zip_archive_data, file_index, &uncompressed_data_size, 0);

        if (extracted_data_buffer != nullptr) {
            const std::string lowercase_name = convertAsciiToLowercase(internal_file_name);
            if (lowercase_name.find("media/") != std::string::npos) {
                std::error_code parent_directory_error;
                std::filesystem::create_directories(
                    safe_disk_entry_path.parent_path(),
                    parent_directory_error
                );
                std::ofstream image_file_stream(safe_disk_entry_path, std::ios::binary);
                if (image_file_stream.is_open()) {
                    image_file_stream.write(
                        static_cast<const char*>(extracted_data_buffer),
                        static_cast<std::streamsize>(uncompressed_data_size)
                    );
                    image_file_stream.close();
                    has_extracted_any_media_file = true;
                }
            } else {
                package_context.xml_cache[internal_file_name] =
                    std::string(static_cast<const char*>(extracted_data_buffer), uncompressed_data_size);
            }
            mz_free(extracted_data_buffer);
        }
    }
    mz_zip_reader_end(&zip_archive_data);

    if (has_extracted_any_media_file) {
        document_data_output.extension_attributes["temporary_media_directory"] =
            temporary_image_directory.u8string();
    } else {
        remove_directory_quietly(temporary_image_directory);
    }

    std::string resolved_document_part_path;
    std::string document_resolution_source;
    const std::string document_xml = resolvePrimaryDocumentPart(
        package_context,
        resolved_document_part_path,
        document_resolution_source
    );

    if (!resolved_document_part_path.empty()) {
        const std::filesystem::path resolved_document_disk_path =
            (package_context.package_root_directory / resolved_document_part_path).lexically_normal();
        const std::filesystem::path resolved_parent_directory = resolved_document_disk_path.parent_path();
        if (!resolved_parent_directory.empty()) {
            package_context.content_directory = resolved_parent_directory;
        }
    }

    std::string resolved_document_relationships_path;
    std::string document_relationships_source;
    const std::string document_relationships_xml = resolveMainDocumentRelationshipsPart(
        package_context,
        resolved_document_part_path,
        resolved_document_relationships_path,
        document_relationships_source
    );
    const std::vector<PackageRelationshipEntry> document_relationship_entries =
        parseRelationshipEntries(document_relationships_xml);

    std::string resolved_numbering_path;
    std::string numbering_resolution_source;
    const std::string numbering_xml = resolveMainDocumentDependentPart(
        package_context,
        document_relationship_entries,
        "/numbering",
        "numbering.xml",
        "numbering.xml",
        resolved_numbering_path,
        numbering_resolution_source
    );

    std::string resolved_styles_path;
    std::string styles_resolution_source;
    const std::string styles_xml = resolveMainDocumentDependentPart(
        package_context,
        document_relationship_entries,
        "/styles",
        "styles.xml",
        "styles.xml",
        resolved_styles_path,
        styles_resolution_source
    );

    std::string resolved_theme_path;
    std::string theme_resolution_source;
    const std::string theme_xml = resolveMainDocumentDependentPart(
        package_context,
        document_relationship_entries,
        "/theme",
        "theme/theme1.xml",
        "theme1.xml",
        resolved_theme_path,
        theme_resolution_source
    );

    std::string resolved_settings_path;
    std::string settings_resolution_source;
    const std::string settings_xml = resolveMainDocumentDependentPart(
        package_context,
        document_relationship_entries,
        "/settings",
        "settings.xml",
        "settings.xml",
        resolved_settings_path,
        settings_resolution_source
    );

    auto reportResolvedPart = [&](
        const std::string& logical_part_name,
        const std::string& actual_package_path,
        const std::string& resolution_source
    ) {
        diagnostics.report(
            ReaderDiagnosticLevel::Info,
            { "DocxReader", "part_resolution", docx_file_path.generic_string(), actual_package_path },
            logical_part_name + " <- "
                + (actual_package_path.empty() ? std::string("(not found)") : actual_package_path)
                + (resolution_source.empty() ? std::string("") : (" [" + resolution_source + "]"))
        );
    };

    reportResolvedPart("document.xml", resolved_document_part_path, document_resolution_source);
    reportResolvedPart(
        "document.xml.rels",
        resolved_document_relationships_path,
        document_relationships_source
    );
    reportResolvedPart("numbering.xml", resolved_numbering_path, numbering_resolution_source);
    reportResolvedPart("styles.xml", resolved_styles_path, styles_resolution_source);
    reportResolvedPart("theme", resolved_theme_path, theme_resolution_source);
    reportResolvedPart("settings.xml", resolved_settings_path, settings_resolution_source);

    if (document_xml.empty()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "document_xml", docx_file_path.generic_string(), "word/document.xml" },
            "Unable to read document.xml from memory."
        );
        if (has_extracted_any_media_file) {
            remove_directory_quietly(temporary_image_directory);
            document_data_output.extension_attributes.erase("temporary_media_directory");
        }
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    DocumentSettings document_settings;
    document_settings.load(settings_xml);
    package_context.default_tab_stop_in_points = document_settings.default_tab_stop_in_points;
    package_context.even_and_odd_headers = document_settings.even_and_odd_headers;
    package_context.default_math_font_family = document_settings.default_math_font_family;
    package_context.default_math_justification = document_settings.default_math_justification;
    package_context.integral_limit_location = document_settings.integral_limit_location;
    package_context.nary_limit_location = document_settings.nary_limit_location;
    document_data_output.extension_attributes["even_and_odd_headers"] = document_settings.even_and_odd_headers;
    document_data_output.extension_attributes["default_tab_stop_in_points"] =
        document_settings.default_tab_stop_in_points;

    NumberingDefinition numbering_definition_object;
    numbering_definition_object.load(numbering_xml);
    ListNumberingCounters list_numbering_counters;

    StylesDefinition styles_definition_object;
    styles_definition_object.load(styles_xml, theme_xml);

    const std::map<std::string, std::string> document_relationships_map =
        parseRelationshipMap(document_relationships_xml);

    pugi::xml_document xml_document_object;
    const unsigned int xml_parse_flags = pugi::parse_default | pugi::parse_ws_pcdata;

    if (!xml_document_object.load_string(document_xml.c_str(), xml_parse_flags)) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml" },
            "Failed to parse the document.xml structure."
        );
        if (has_extracted_any_media_file) {
            remove_directory_quietly(temporary_image_directory);
            document_data_output.extension_attributes.erase("temporary_media_directory");
        }
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    pugi::xml_node document_body_node = xml_document_object.child("w:document").child("w:body");
    if (!document_body_node) {
        document_body_node = xml_document_object.child("document").child("body");
    }
    if (!document_body_node) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml" },
            "The <w:body> element was not found."
        );
        if (has_extracted_any_media_file) {
            remove_directory_quietly(temporary_image_directory);
            document_data_output.extension_attributes.erase("temporary_media_directory");
        }
        document_data_output.extension_attributes["reader_has_fatal_error"] = true;
        return document_data_output;
    }

    std::vector<pugi::xml_node> all_section_property_nodes;
    collectAllSectionNodes(document_body_node, all_section_property_nodes);

    if (!all_section_property_nodes.empty()) {
        parsePageSetup(all_section_property_nodes.front(), document_data_output.page_setup);
    }

    CoreLogic::PageSetup active_page_setup = document_data_output.page_setup;

    parseNodeIntoBlocks(
        document_body_node,
        document_data_output.document_blocks,
        numbering_definition_object,
        list_numbering_counters,
        styles_definition_object,
        document_relationships_map,
        package_context,
        active_page_setup
    );

    using HeaderFooterPartKey = std::tuple<bool, int, std::string>;
    std::set<HeaderFooterPartKey> seen_header_footer_parts;

    auto processHeaderFooterReferenceList = [&](
        const std::vector<HeaderFooterReference>& reference_list,
        bool is_footer_band,
        CoreLogic::PageSetup& section_page_setup
    ) {
        for (const HeaderFooterReference& reference_data : reference_list) {
            if (reference_data.relationship_id.empty()) {
                continue;
            }
            const HeaderFooterPartKey deduplication_key{
                is_footer_band,
                static_cast<int>(reference_data.reference_type),
                reference_data.relationship_id
            };
            if (seen_header_footer_parts.count(deduplication_key) > 0) {
                continue;
            }

            const std::string resolved_target_path =
                findRelationshipTarget(document_relationships_map, reference_data.relationship_id);
            if (resolved_target_path.empty()) {
                continue;
            }

            HeaderFooterPart band_part_data;
            band_part_data.part_name = resolved_target_path;
            band_part_data.relationship_id = reference_data.relationship_id;
            band_part_data.reference_type = reference_data.reference_type;
            band_part_data.is_footer = is_footer_band;

            const std::filesystem::path resolved_part_disk_path = resolveRelationshipTargetPath(
                package_context.package_root_directory,
                package_context.content_directory,
                resolved_target_path
            );
            const std::string normalized_part_package_path = convertDiskPathToPackageRelative(
                package_context.package_root_directory,
                resolved_part_disk_path
            );
            std::string part_relationships_content;
            if (!normalized_part_package_path.empty()) {
                const std::string normalized_relationships_path =
                    buildRelationshipFilePathForPart(normalized_part_package_path);
                package_context.tryFindExactFile(normalized_relationships_path, part_relationships_content);
            }
            if (part_relationships_content.empty()) {
                const std::string part_relationships_path = buildRelationshipFilePathForPart(resolved_target_path);
                part_relationships_content = package_context.findFile(part_relationships_path);
            }
            std::map<std::string, std::string> part_relationships_map = document_relationships_map;
            if (!part_relationships_content.empty()) {
                const std::map<std::string, std::string> specific_map =
                    parseRelationshipMap(part_relationships_content);
                for (const auto& [entry_key, entry_target] : specific_map) {
                    part_relationships_map[entry_key] = entry_target;
                }
            }

            parseHeaderFooterPart(
                package_context,
                resolved_target_path,
                numbering_definition_object,
                list_numbering_counters,
                styles_definition_object,
                part_relationships_map,
                band_part_data,
                section_page_setup
            );

            if (!band_part_data.content.empty()) {
                document_data_output.header_footer_parts.push_back(std::move(band_part_data));
                seen_header_footer_parts.insert(deduplication_key);
            }
        }
    };

    for (pugi::xml_node section_property_node : all_section_property_nodes) {
        InputSectionBreak section_break_data;
        parsePageSetup(section_property_node, section_break_data.section_page_setup);
        parseSectionBreakReferences(section_property_node, section_break_data);

        processHeaderFooterReferenceList(
            section_break_data.header_part_references,
            false,
            section_break_data.section_page_setup
        );
        processHeaderFooterReferenceList(
            section_break_data.footer_part_references,
            true,
            section_break_data.section_page_setup
        );
    }

    return document_data_output;
}

} // namespace DocumentReaders