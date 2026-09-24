#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_styles.h" // parseRunProperties, resolveRelationshipTargetPath
#include "core/d2p/DiagnosticLog.h"
#include <sstream>

namespace DocumentReaders {
namespace internal {

namespace {
    pugi::xml_node findFirstDescendant(pugi::xml_node node, const std::string& name) {
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            if (std::string(child.name()) == name) return child;
            pugi::xml_node descendant = findFirstDescendant(child, name);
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

        // Xử lý hình ảnh dạng drawing
        pugi::xml_node drawing_node = run_node.child("w:drawing");
        if (drawing_node) {
            pugi::xml_node blip_node = findFirstDescendant(drawing_node, "a:blip");
            if (blip_node) {
                std::string relationship_id = blip_node.attribute("r:embed").as_string();
                auto it = image_relationships.find(relationship_id);
                if (it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(
                        package_root_directory, content_directory, it->second).string();
                    pugi::xml_node extent_node = findFirstDescendant(drawing_node, "wp:extent");
                    if (extent_node) {
                        image.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
                        image.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
                    }
                    if (findFirstDescendant(drawing_node, "wp:anchor")) image.is_floating = true;
                    if (findFirstDescendant(drawing_node, "wp:wrapSquare"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Square;
                    else if (findFirstDescendant(drawing_node, "wp:wrapTight"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Tight;
                    else if (findFirstDescendant(drawing_node, "wp:wrapThrough"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Through;
                    else if (findFirstDescendant(drawing_node, "wp:wrapTopAndBottom"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::TopBottom;
                    pugi::xml_node pos_offset_node = findFirstDescendant(drawing_node, "wp:posOffset");
                    if (pos_offset_node)
                        image.offset_x_in_points = pos_offset_node.text().as_int() / 12700.0f;
                    pugi::xml_node pos_v_node = findFirstDescendant(drawing_node, "wp:positionV");
                    if (pos_v_node) {
                        pugi::xml_node pos_offset_v = pos_v_node.child("wp:posOffset");
                        if (pos_offset_v)
                            image.offset_y_in_points = pos_offset_v.text().as_int() / 12700.0f;
                    }
                    pugi::xml_node rotation_node = findFirstDescendant(drawing_node, "a:rotation");
                    if (rotation_node)
                        image.rotation_degrees = rotation_node.text().as_float();
                    extraction.images.push_back(image);
                }
            } else {
                const bool has_line_geometry = findFirstDescendant(drawing_node, "a:ln")
                    || findFirstDescendant(drawing_node, "a:prstGeom");
                CoreLogic::DiagnosticLog::append(
                    "DocxReader",
                    std::string("event=unsupported_drawing type=")
                        + (has_line_geometry ? "shape_or_line" : "drawing")
                        + " reason=no_image_relationship");
            }
        }

        // Xử lý hình ảnh dạng pict (VML)
        pugi::xml_node pict_node = run_node.child("w:pict");
        if (pict_node) {
            pugi::xml_node imagedata_node = findFirstDescendant(pict_node, "v:imagedata");
            if (imagedata_node) {
                std::string relationship_id = imagedata_node.attribute("r:id").as_string();
                auto it = image_relationships.find(relationship_id);
                if (it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(
                        package_root_directory, content_directory, it->second).string();
                    pugi::xml_node shape_node = findFirstDescendant(pict_node, "v:shape");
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
                        + (findFirstDescendant(pict_node, "v:line") ? "line" : "shape")
                        + " reason=no_image_data");
            }
        }

        // Xử lý các node con: text, line break, tab
        for (pugi::xml_node child = run_node.first_child(); child; child = child.next_sibling()) {
            std::string node_name = child.name();
            CoreLogic::InputTextRun run = current_run;
            if (node_name == "w:t") {
                std::string raw_text = child.text().as_string();
                if (raw_text.empty()) continue;
                run.text_content = raw_text;
                extraction.text_runs.push_back(run);
            }
            else if (node_name == "w:br") {
                if (child.attribute("w:type").as_string() == std::string("page")) {
                    extraction.contains_page_break = true;
                    continue;
                }
                run.text_content = "\n";
                extraction.text_runs.push_back(run);
            }
            else if (node_name == "w:tab") {
                run.text_content = "\t";
                extraction.text_runs.push_back(run);
            }
        }
    }
} // anonymous namespace

// ============================================================
// extractRunsRecursive
// ============================================================
void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                          const StylesDefinition& styles_definition,
                          const CoreLogic::InputTextRun& base_run_style,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& content_directory) {
    if (!node) return;
    if (std::string(node.name()) == "w:r") {
        processRunNode(node, extraction, styles_definition, base_run_style,
                       image_relationships, package_root_directory, content_directory);
        return;
    }
    if (std::string(node.name()) == "w:sdt") {
        pugi::xml_node sdt_properties = node.child("w:sdtPr");
        if (sdt_properties && sdt_properties.child("w:placeholder")) return;
    }
    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        extractRunsRecursive(child, extraction, styles_definition, base_run_style,
                             image_relationships, package_root_directory, content_directory);
    }
}

} // namespace internal
} // namespace DocumentReaders