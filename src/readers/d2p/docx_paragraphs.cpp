#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_styles.h"
#include "core/d2p/DiagnosticLog.h"
#include <sstream>
#include <algorithm>

#ifndef UTF8PROC_STATIC
#define UTF8PROC_STATIC
#endif
#include <utf8proc.h>

namespace DocumentReaders {
namespace internal {

// Memory cache for unzipped XML parts (shared across translation units)
extern std::map<std::string, std::string> in_memory_xml_cache;

namespace {
    std::string normalizeToNFC(const std::string& input_text) {
        if (input_text.empty()) return "";
        utf8proc_uint8_t* result = utf8proc_NFC(reinterpret_cast<const utf8proc_uint8_t*>(input_text.c_str()));
        if (!result) return input_text;
        std::string normalized_str(reinterpret_cast<char*>(result));
        free(result);
        return normalized_str;
    }

    bool isPlaceholderText(const std::string& text) {
        if (text.empty()) return false;
        std::string lower = text;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (lower.find("choisissez un") != std::string::npos ||
            lower.find("choose an item") != std::string::npos ||
            lower.find("choose an element") != std::string::npos ||
            lower.find("select an item") != std::string::npos) {
            return true;
        }
        return false;
    }

    std::string getLocalName(const char* name) {
        if (!name) return "";
        std::string s(name);
        size_t pos = s.find(':');
        return (pos != std::string::npos) ? s.substr(pos + 1) : s;
    }

    pugi::xml_node findDescendantByLocalName(pugi::xml_node node, const std::string& target_local_name) {
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            if (getLocalName(child.name()) == target_local_name) return child;
            pugi::xml_node descendant = findDescendantByLocalName(child, target_local_name);
            if (descendant) return descendant;
        }
        return {};
    }

    void parseVmlShapeSize(const std::string& style_attribute, float& width_in_points, float& height_in_points) {
        if (style_attribute.empty()) return;
        std::istringstream style_stream(style_attribute);
        std::string token;
        while (std::getline(style_stream, token, ';')) {
            std::string::size_type colon_position = token.find(':');
            if (colon_position == std::string::npos) continue;
            std::string key = token.substr(0, colon_position);
            std::string value = token.substr(colon_position + 1);
            while (!key.empty() && key.back() == ' ') key.pop_back();
            while (!value.empty() && value.front() == ' ') value.erase(0, 1);
            if (key == "width") width_in_points = std::stof(value);
            else if (key == "height") height_in_points = std::stof(value);
        }
    }

    // Resolves user-entered values from bound customXml data sources
    std::string getCustomXmlBoundValue(pugi::xml_node sdt_node) {
        pugi::xml_node sdt_pr = sdt_node.child("w:sdtPr");
        if (!sdt_pr) sdt_pr = findDescendantByLocalName(sdt_node, "sdtPr");
        if (!sdt_pr) return "";

        pugi::xml_node data_binding = sdt_pr.child("w:dataBinding");
        if (!data_binding) data_binding = findDescendantByLocalName(sdt_pr, "dataBinding");
        if (!data_binding) return "";

        std::string xpath_str = data_binding.attribute("w:xpath").as_string();
        if (xpath_str.empty()) xpath_str = data_binding.attribute("xpath").as_string();
        if (xpath_str.empty()) {
            for (pugi::xml_attribute attr : data_binding.attributes()) {
                if (getLocalName(attr.name()) == "xpath") {
                    xpath_str = attr.value();
                    break;
                }
            }
        }
        if (xpath_str.empty()) return "";

        // Extract leaf element tag (e.g., "/ns0:root[1]/ns0:Hovaten[1]" -> "Hovaten")
        std::string target_element = xpath_str;
        size_t last_slash = target_element.rfind('/');
        if (last_slash != std::string::npos) target_element = target_element.substr(last_slash + 1);
        size_t bracket_pos = target_element.find('[');
        if (bracket_pos != std::string::npos) target_element = target_element.substr(0, bracket_pos);
        size_t colon_pos = target_element.find(':');
        if (colon_pos != std::string::npos) target_element = target_element.substr(colon_pos + 1);

        if (target_element.empty()) return "";

        // Search across all customXml files in the unzipped package cache
        for (const auto& cache_pair : in_memory_xml_cache) {
            std::string key = cache_pair.first;
            std::transform(key.begin(), key.end(), key.begin(), ::tolower);
            if ((key.find("customxml") != std::string::npos || key.find("item") != std::string::npos) &&
                key.find(".xml") != std::string::npos && key.find(".rels") == std::string::npos) {
                
                pugi::xml_document xml_doc;
                if (xml_doc.load_string(cache_pair.second.c_str())) {
                    pugi::xml_node target_node = findDescendantByLocalName(xml_doc, target_element);
                    if (target_node) {
                        std::string value = target_node.text().as_string();
                        if (!value.empty() && !isPlaceholderText(value)) return normalizeToNFC(value);
                    }
                }
            }
        }

        return "";
    }

    void processRunNode(pugi::xml_node run_node, ParagraphExtraction& extraction,
                        const StylesDefinition& styles_definition,
                        const CoreLogic::InputTextRun& base_run_style,
                        const std::map<std::string, std::string>& image_relationships,
                        const std::filesystem::path& package_root_directory,
                        const std::filesystem::path& content_directory) {
        if (run_node.child("w:footnoteReference") || run_node.child("w:endnoteReference")) return;

        pugi::xml_node run_properties_node = run_node.child("w:rPr");
        if (run_properties_node && run_properties_node.child("w:vanish")) return;

        CoreLogic::InputTextRun current_run = base_run_style;
        if (run_properties_node && run_properties_node.child("w:rStyle")) {
            styles_definition.applyCharacterStyleBase(current_run,
                run_properties_node.child("w:rStyle").attribute("w:val").as_string());
        }
        parseRunProperties(run_properties_node, current_run, styles_definition.themeFonts());

        // Process drawing elements
        pugi::xml_node drawing_node = run_node.child("w:drawing");
        if (drawing_node) {
            pugi::xml_node blip_node = findDescendantByLocalName(drawing_node, "blip");
            if (blip_node) {
                std::string relationship_id = blip_node.attribute("r:embed").as_string();
                auto it = image_relationships.find(relationship_id);
                if (it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(
                        package_root_directory, content_directory, it->second).string();
                    pugi::xml_node extent_node = findDescendantByLocalName(drawing_node, "extent");
                    if (extent_node) {
                        image.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
                        image.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
                    }
                    if (findDescendantByLocalName(drawing_node, "anchor")) image.is_floating = true;
                    if (findDescendantByLocalName(drawing_node, "wrapSquare"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Square;
                    else if (findDescendantByLocalName(drawing_node, "wrapTight"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Tight;
                    else if (findDescendantByLocalName(drawing_node, "wrapThrough"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Through;
                    else if (findDescendantByLocalName(drawing_node, "wrapTopAndBottom"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::TopBottom;
                    pugi::xml_node pos_offset_node = findDescendantByLocalName(drawing_node, "posOffset");
                    if (pos_offset_node)
                        image.offset_x_in_points = pos_offset_node.text().as_int() / 12700.0f;
                    pugi::xml_node pos_v_node = findDescendantByLocalName(drawing_node, "positionV");
                    if (pos_v_node) {
                        pugi::xml_node pos_offset_v = pos_v_node.child("wp:posOffset");
                        if (!pos_offset_v) pos_offset_v = findDescendantByLocalName(pos_v_node, "posOffset");
                        if (pos_offset_v)
                            image.offset_y_in_points = pos_offset_v.text().as_int() / 12700.0f;
                    }
                    pugi::xml_node rotation_node = findDescendantByLocalName(drawing_node, "rotation");
                    if (rotation_node)
                        image.rotation_degrees = rotation_node.text().as_float();
                    extraction.images.push_back(image);
                }
            } else {
                const bool has_line_geometry = findDescendantByLocalName(drawing_node, "ln")
                    || findDescendantByLocalName(drawing_node, "prstGeom");
                CoreLogic::DiagnosticLog::append(
                    "DocxReader",
                    std::string("event=unsupported_drawing type=")
                        + (has_line_geometry ? "shape_or_line" : "drawing")
                        + " reason=no_image_relationship");
            }
        }

        // Process pict elements (VML)
        pugi::xml_node pict_node = run_node.child("w:pict");
        if (pict_node) {
            pugi::xml_node imagedata_node = findDescendantByLocalName(pict_node, "imagedata");
            if (imagedata_node) {
                std::string relationship_id = imagedata_node.attribute("r:id").as_string();
                auto it = image_relationships.find(relationship_id);
                if (it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(
                        package_root_directory, content_directory, it->second).string();
                    pugi::xml_node shape_node = findDescendantByLocalName(pict_node, "shape");
                    if (shape_node) {
                        std::string style_attribute = shape_node.attribute("style").as_string();
                        parseVmlShapeSize(style_attribute, image.width_in_points, image.height_in_points);
                        if (style_attribute.find("position:absolute") != std::string::npos)
                            image.is_floating = true;
                    }
                    extraction.images.push_back(image);
                }
            } else {
                CoreLogic::DiagnosticLog::append(
                    "DocxReader",
                    std::string("event=unsupported_vml type=")
                        + (findDescendantByLocalName(pict_node, "line") ? "line" : "shape")
                        + " reason=no_image_data");
            }
        }

        // Process child text, breaks, tabs
        for (pugi::xml_node child = run_node.first_child(); child; child = child.next_sibling()) {
            std::string node_local = getLocalName(child.name());
            CoreLogic::InputTextRun run = current_run;
            if (node_local == "t") {
                std::string raw_text = child.text().as_string();
                if (raw_text.empty() || isPlaceholderText(raw_text)) continue;
                run.text_content = normalizeToNFC(raw_text);
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "br") {
                if (child.attribute("w:type").as_string() == std::string("page") ||
                    child.attribute("type").as_string() == std::string("page")) {
                    extraction.contains_page_break = true;
                    continue;
                }
                run.text_content = "\n";
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "tab") {
                run.text_content = "\t";
                extraction.text_runs.push_back(run);
            }
        }
    }
} // anonymous namespace

void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                          const StylesDefinition& styles_definition,
                          const CoreLogic::InputTextRun& base_run_style,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& content_directory) {
    if (!node) return;

    const std::string node_local = getLocalName(node.name());

    if (node_local == "r") {
        processRunNode(node, extraction, styles_definition, base_run_style,
                       image_relationships, package_root_directory, content_directory);
        return;
    }

    if (node_local == "sdt") {
        pugi::xml_node sdt_pr = node.child("w:sdtPr");
        if (!sdt_pr) sdt_pr = findDescendantByLocalName(node, "sdtPr");

        // Suppress SDT if showingPlcHdr is set (unfilled placeholder control)
        if (sdt_pr && findDescendantByLocalName(sdt_pr, "showingPlcHdr")) {
            return;
        }

        std::string bound_value = getCustomXmlBoundValue(node);
        if (!bound_value.empty() && !isPlaceholderText(bound_value)) {
            CoreLogic::InputTextRun run = base_run_style;
            pugi::xml_node sdt_content = node.child("w:sdtContent");
            if (!sdt_content) sdt_content = findDescendantByLocalName(node, "sdtContent");
            if (sdt_content) {
                pugi::xml_node inner_rPr = findDescendantByLocalName(sdt_content, "rPr");
                if (inner_rPr) {
                    parseRunProperties(inner_rPr, run, styles_definition.themeFonts());
                }
            }
            run.text_content = bound_value;
            extraction.text_runs.push_back(run);
            return;
        }

        pugi::xml_node sdt_content = node.child("w:sdtContent");
        if (!sdt_content) sdt_content = findDescendantByLocalName(node, "sdtContent");
        if (sdt_content) {
            ParagraphExtraction sdt_extraction;
            for (pugi::xml_node child = sdt_content.first_child(); child; child = child.next_sibling()) {
                extractRunsRecursive(child, sdt_extraction, styles_definition, base_run_style,
                                     image_relationships, package_root_directory, content_directory);
            }
            for (const auto& run : sdt_extraction.text_runs) {
                if (!isPlaceholderText(run.text_content)) {
                    extraction.text_runs.push_back(run);
                }
            }
            for (const auto& img : sdt_extraction.images) {
                extraction.images.push_back(img);
            }
            if (sdt_extraction.contains_page_break) extraction.contains_page_break = true;
        }
        return;
    }

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        extractRunsRecursive(child, extraction, styles_definition, base_run_style,
                             image_relationships, package_root_directory, content_directory);
    }
}

} // namespace internal
} // namespace DocumentReaders