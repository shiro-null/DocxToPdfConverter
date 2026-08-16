#pragma once

#include <pugixml.hpp>
#include <string>
#include <sstream>
#include <map>
#include <filesystem>
#include "readers/d2p/docx_internal.h"

namespace DocumentReaders {
namespace internal {

    namespace {
        pugi::xml_node find_first_descendant(pugi::xml_node node, const std::string& name) {
            for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
                if (std::string(child.name()) == name) return child;
                pugi::xml_node descendant = find_first_descendant(child, name);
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
    }

    void processRunNode(pugi::xml_node r_node, ParagraphExtraction& extraction,
                        const StylesDefinition& styles_definition, const CoreLogic::InputTextRun& style_base_run,
                        const std::map<std::string, std::string>& image_relationships,
                        const std::filesystem::path& package_root_directory,
                        const std::filesystem::path& word_directory) {
        if (r_node.child("w:footnoteReference") || r_node.child("w:endnoteReference")) return;

        pugi::xml_node rPr_node = r_node.child("w:rPr");
        if (rPr_node && rPr_node.child("w:vanish")) return;

        CoreLogic::InputTextRun base_run = style_base_run;
        if (rPr_node && rPr_node.child("w:rStyle"))
            styles_definition.applyCharacterStyleBase(base_run, rPr_node.child("w:rStyle").attribute("w:val").as_string());
        parseRunProperties(rPr_node, base_run, styles_definition.themeFonts());

        pugi::xml_node drawing_node = r_node.child("w:drawing");
        if (drawing_node) {
            pugi::xml_node blip_node = find_first_descendant(drawing_node, "a:blip");
            if (blip_node) {
                std::string rel_id = blip_node.attribute("r:embed").as_string();
                auto relationship_it = image_relationships.find(rel_id);
                if (relationship_it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(package_root_directory, word_directory, relationship_it->second).string();
                    pugi::xml_node extent_node = find_first_descendant(drawing_node, "wp:extent");
                    if (extent_node) {
                        image.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
                        image.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
                    }
                    if (find_first_descendant(drawing_node, "wp:anchor")) image.is_floating = true;
                    if (find_first_descendant(drawing_node, "wp:wrapSquare"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Square;
                    else if (find_first_descendant(drawing_node, "wp:wrapTight"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Tight;
                    else if (find_first_descendant(drawing_node, "wp:wrapThrough"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::Through;
                    else if (find_first_descendant(drawing_node, "wp:wrapTopAndBottom"))
                        image.wrap_type = CoreLogic::InputImage::WrapType::TopBottom;
                    pugi::xml_node pos_offset_node = find_first_descendant(drawing_node, "wp:posOffset");
                    if (pos_offset_node)
                        image.offset_x_in_points = pos_offset_node.text().as_int() / 12700.0f;
                    pugi::xml_node pos_v_node = find_first_descendant(drawing_node, "wp:positionV");
                    if (pos_v_node) {
                        pugi::xml_node pos_offset_v = pos_v_node.child("wp:posOffset");
                        if (pos_offset_v)
                            image.offset_y_in_points = pos_offset_v.text().as_int() / 12700.0f;
                    }
                    pugi::xml_node rotation_node = find_first_descendant(drawing_node, "a:rotation");
                    if (rotation_node)
                        image.rotation_degrees = rotation_node.text().as_float();
                    extraction.images.push_back(image);
                }
            }
        }

        pugi::xml_node pict_node = r_node.child("w:pict");
        if (pict_node) {
            pugi::xml_node imagedata_node = find_first_descendant(pict_node, "v:imagedata");
            if (imagedata_node) {
                std::string rel_id = imagedata_node.attribute("r:id").as_string();
                auto relationship_it = image_relationships.find(rel_id);
                if (relationship_it != image_relationships.end()) {
                    CoreLogic::InputImage image;
                    image.image_file_path = resolveRelationshipTargetPath(package_root_directory, word_directory, relationship_it->second).string();
                    pugi::xml_node shape_node = find_first_descendant(pict_node, "v:shape");
                    if (shape_node) {
                        std::string style_attribute = shape_node.attribute("style").as_string();
                        parseVmlShapeSize(style_attribute, image.width_in_points, image.height_in_points);
                        if (style_attribute.find("position:absolute") != std::string::npos)
                            image.is_floating = true;
                    }
                    extraction.images.push_back(image);
                }
            }
        }

        for (pugi::xml_node child = r_node.first_child(); child; child = child.next_sibling()) {
            std::string node_name = child.name();
            CoreLogic::InputTextRun run = base_run;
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
                run.text_content = "    ";
                extraction.text_runs.push_back(run);
            }
        }
    }

    void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                              const StylesDefinition& styles_definition, const CoreLogic::InputTextRun& style_base_run,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory) {
        if (!node) return;
        if (std::string(node.name()) == "w:r") {
            processRunNode(node, extraction, styles_definition, style_base_run,
                           image_relationships, package_root_directory, word_directory);
            return;
        }
        if (std::string(node.name()) == "w:sdt") {
            pugi::xml_node sdt_pr_node = node.child("w:sdtPr");
            if (sdt_pr_node && sdt_pr_node.child("w:placeholder")) return;
        }
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                 image_relationships, package_root_directory, word_directory);
        }
    }

} // namespace internal
} // namespace DocumentReaders