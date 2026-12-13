#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_math.h"
#include "readers/d2p/LegacySymbolEncodingTable.h"
#include "core/d2p/DocumentData.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace DocumentReaders {
namespace internal {

namespace {

    struct FloatingBoxInformation {
        bool is_floating = false;
        float offset_x_in_points = 0.0f;
        float offset_y_in_points = 0.0f;
        float width_in_points = 0.0f;
        float height_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        float inset_left_in_points = 7.2f;
        float inset_right_in_points = 7.2f;
        float inset_top_in_points = 3.6f;
        float inset_bottom_in_points = 3.6f;
        std::string relative_from_horizontal = "column";
        std::string relative_from_vertical = "paragraph";
        std::string align_horizontal = "";
        std::string align_vertical = "";
    };

    struct DynamicFieldState {
        bool is_inside_complex_field = false;
        std::string accumulated_instruction = "";
        CoreLogic::DynamicFieldType current_field_type = CoreLogic::DynamicFieldType::None;
    };

    struct FieldCharacterInformation {
        bool has_field_character = false;
        std::string field_character_type = "";
    };

    bool isInlinePageBreakMarkerRun(const CoreLogic::InputTextRun& text_run) {
        const auto iterator = text_run.extension_attributes.find("is_inline_page_break");
        if (iterator == text_run.extension_attributes.end()) {
            return false;
        }
        if (const bool* flag_pointer = std::get_if<bool>(&iterator->second)) {
            return *flag_pointer;
        }
        return false;
    }

    std::string toLowercaseAscii(std::string input_text) {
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

    std::string toUppercaseAscii(std::string input_text) {
        std::transform(
            input_text.begin(),
            input_text.end(),
            input_text.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::toupper(character));
            }
        );
        return input_text;
    }

    void appendUtf8CodePoint(std::uint32_t code_point, std::string& target_string) {
        if (code_point <= 0x7FU) {
            target_string.push_back(static_cast<char>(code_point));
        } else if (code_point <= 0x7FFU) {
            target_string.push_back(static_cast<char>(0xC0U | (code_point >> 6)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else if (code_point <= 0xFFFFU) {
            target_string.push_back(static_cast<char>(0xE0U | (code_point >> 12)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else if (code_point <= 0x10FFFFU) {
            target_string.push_back(static_cast<char>(0xF0U | (code_point >> 18)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 12) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        }
    }

    bool isStandaloneKeyword(const std::string& text_content, const std::string& keyword) {
        std::size_t match_position = text_content.find(keyword);
        while (match_position != std::string::npos) {
            const bool character_before_is_boundary =
                (match_position == 0) ||
                !std::isalnum(static_cast<unsigned char>(text_content[match_position - 1]));
            const std::size_t match_end_position = match_position + keyword.length();
            const bool character_after_is_boundary =
                (match_end_position >= text_content.length()) ||
                !std::isalnum(static_cast<unsigned char>(text_content[match_end_position]));

            if (character_before_is_boundary && character_after_is_boundary) {
                return true;
            }
            match_position = text_content.find(keyword, match_position + 1);
        }
        return false;
    }

    CoreLogic::DynamicFieldType parseDynamicFieldTypeFromInstruction(const std::string& instruction_text) {
        if (instruction_text.empty()) {
            return CoreLogic::DynamicFieldType::None;
        }
        const std::string uppercase_instruction = toUppercaseAscii(instruction_text);

        if (isStandaloneKeyword(uppercase_instruction, "SECTIONPAGES")) {
            return CoreLogic::DynamicFieldType::SectionPages;
        }
        if (isStandaloneKeyword(uppercase_instruction, "NUMPAGES")) {
            return CoreLogic::DynamicFieldType::TotalPages;
        }
        if (isStandaloneKeyword(uppercase_instruction, "PAGE")) {
            return CoreLogic::DynamicFieldType::PageNumber;
        }
        return CoreLogic::DynamicFieldType::None;
    }

    std::string getLocalXmlName(const char* qualified_name) {
        if (qualified_name == nullptr) {
            return "";
        }
        const std::string full_name(qualified_name);
        const std::size_t colon_position = full_name.find(':');
        return (colon_position != std::string::npos) ? full_name.substr(colon_position + 1) : full_name;
    }

    pugi::xml_node findDescendantByLocalName(pugi::xml_node parent_node, const std::string& target_local_name) {
        for (pugi::xml_node child_node = parent_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalXmlName(child_node.name()) == target_local_name) {
                return child_node;
            }
            pugi::xml_node descendant_node = findDescendantByLocalName(child_node, target_local_name);
            if (descendant_node) {
                return descendant_node;
            }
        }
        return {};
    }

    FieldCharacterInformation getFieldCharacterInformation(pugi::xml_node run_node) {
        FieldCharacterInformation information;
        pugi::xml_node field_character_node = run_node.child("w:fldChar");
        if (!field_character_node) {
            field_character_node = findDescendantByLocalName(run_node, "fldChar");
        }
        if (field_character_node) {
            information.has_field_character = true;
            information.field_character_type = field_character_node.attribute("w:fldCharType").as_string();
            if (information.field_character_type.empty()) {
                information.field_character_type = field_character_node.attribute("fldCharType").as_string();
            }
        }
        return information;
    }

    std::string getFieldInstructionText(pugi::xml_node run_node) {
        pugi::xml_node instruction_node = run_node.child("w:instrText");
        if (!instruction_node) {
            instruction_node = findDescendantByLocalName(run_node, "instrText");
        }
        if (instruction_node) {
            return instruction_node.text().as_string();
        }
        return "";
    }

    bool isPlaceholderText(const std::string& candidate_text) {
        if (candidate_text.empty()) {
            return false;
        }
        const std::string lowercase_text = toLowercaseAscii(candidate_text);
        return (lowercase_text.find("choisissez un") != std::string::npos ||
                lowercase_text.find("choose an item") != std::string::npos ||
                lowercase_text.find("choose an element") != std::string::npos ||
                lowercase_text.find("select an item") != std::string::npos);
    }

    float parseCssLengthToPoints(const std::string& raw_value, float fallback_points) {
        std::string trimmed_value = raw_value;
        while (!trimmed_value.empty() && std::isspace(static_cast<unsigned char>(trimmed_value.back())) != 0) {
            trimmed_value.pop_back();
        }
        while (!trimmed_value.empty() && std::isspace(static_cast<unsigned char>(trimmed_value.front())) != 0) {
            trimmed_value.erase(0, 1);
        }
        if (trimmed_value.empty()) {
            return fallback_points;
        }
        try {
            std::size_t parsed_length = 0;
            const float numeric_value = std::stof(trimmed_value, &parsed_length);
            std::string unit_suffix = toLowercaseAscii(trimmed_value.substr(parsed_length));
            while (!unit_suffix.empty() && std::isspace(static_cast<unsigned char>(unit_suffix.front())) != 0) {
                unit_suffix.erase(0, 1);
            }
            float points_value = numeric_value;
            if (unit_suffix == "in") {
                points_value = numeric_value * 72.0f;
            } else if (unit_suffix == "cm") {
                points_value = numeric_value * (72.0f / 2.54f);
            } else if (unit_suffix == "mm") {
                points_value = numeric_value * (72.0f / 25.4f);
            } else if (unit_suffix == "px") {
                points_value = numeric_value * 0.75f;
            }
            return std::max(0.0f, points_value);
        } catch (...) {
            return fallback_points;
        }
    }

    void parseVmlShapeGeometry(pugi::xml_node shape_node, pugi::xml_node textbox_node, FloatingBoxInformation& box_information) {
        if (!shape_node) {
            return;
        }
        const std::string style_attribute = shape_node.attribute("style").as_string();
        if (style_attribute.empty()) {
            return;
        }

        box_information.is_floating = (style_attribute.find("position:absolute") != std::string::npos);

        std::istringstream style_stream(style_attribute);
        std::string token;
        while (std::getline(style_stream, token, ';')) {
            const std::size_t colon_position = token.find(':');
            if (colon_position == std::string::npos) {
                continue;
            }
            std::string property_key = token.substr(0, colon_position);
            std::string property_value = token.substr(colon_position + 1);
            while (!property_key.empty() && property_key.back() == ' ') {
                property_key.pop_back();
            }
            while (!property_key.empty() && property_key.front() == ' ') {
                property_key.erase(0, 1);
            }
            while (!property_value.empty() && property_value.front() == ' ') {
                property_value.erase(0, 1);
            }

            try {
                if (property_key == "width") {
                    box_information.width_in_points = std::stof(property_value);
                } else if (property_key == "height") {
                    box_information.height_in_points = std::stof(property_value);
                } else if (property_key == "margin-left") {
                    box_information.offset_x_in_points = std::stof(property_value);
                } else if (property_key == "margin-top") {
                    box_information.offset_y_in_points = std::stof(property_value);
                } else if (property_key == "rotation") {
                    box_information.rotation_degrees = std::stof(property_value);
                } else if (property_key == "mso-position-horizontal-relative") {
                    box_information.relative_from_horizontal = property_value;
                } else if (property_key == "mso-position-vertical-relative") {
                    box_information.relative_from_vertical = property_value;
                }
            } catch (...) {
            }
        }

        if (textbox_node) {
            const std::string inset_attribute = textbox_node.attribute("inset").as_string();
            if (!inset_attribute.empty()) {
                std::vector<std::string> inset_parts;
                std::istringstream inset_stream(inset_attribute);
                std::string inset_part;
                while (std::getline(inset_stream, inset_part, ',')) {
                    inset_parts.push_back(inset_part);
                }
                if (inset_parts.size() >= 1) {
                    box_information.inset_left_in_points =
                        parseCssLengthToPoints(inset_parts[0], box_information.inset_left_in_points);
                }
                if (inset_parts.size() >= 2) {
                    box_information.inset_top_in_points =
                        parseCssLengthToPoints(inset_parts[1], box_information.inset_top_in_points);
                }
                if (inset_parts.size() >= 3) {
                    box_information.inset_right_in_points =
                        parseCssLengthToPoints(inset_parts[2], box_information.inset_right_in_points);
                }
                if (inset_parts.size() >= 4) {
                    box_information.inset_bottom_in_points =
                        parseCssLengthToPoints(inset_parts[3], box_information.inset_bottom_in_points);
                }
            }
        }
    }

    void parseDrawingMarkupGeometry(pugi::xml_node drawing_node, FloatingBoxInformation& box_information) {
        if (!drawing_node) {
            return;
        }

        pugi::xml_node anchor_node = findDescendantByLocalName(drawing_node, "anchor");
        box_information.is_floating = static_cast<bool>(anchor_node);

        pugi::xml_node extent_node = findDescendantByLocalName(drawing_node, "extent");
        if (extent_node) {
            box_information.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
            box_information.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
        }

        pugi::xml_node transform_node = findDescendantByLocalName(drawing_node, "xfrm");
        if (transform_node && transform_node.attribute("rot")) {
            const long long raw_rotation_units = transform_node.attribute("rot").as_llong(0);
            box_information.rotation_degrees = static_cast<float>(raw_rotation_units) / 60000.0f;
        }

        if (anchor_node) {
            pugi::xml_node horizontal_position_node = findDescendantByLocalName(anchor_node, "positionH");
            if (horizontal_position_node) {
                box_information.relative_from_horizontal =
                    horizontal_position_node.attribute("relativeFrom").as_string("column");
                pugi::xml_node offset_node = findDescendantByLocalName(horizontal_position_node, "posOffset");
                if (offset_node) {
                    box_information.offset_x_in_points = offset_node.text().as_int() / 12700.0f;
                } else {
                    pugi::xml_node align_node = findDescendantByLocalName(horizontal_position_node, "align");
                    if (align_node) {
                        box_information.align_horizontal = toLowercaseAscii(align_node.text().as_string());
                        if (box_information.align_horizontal == "left") {
                            box_information.offset_x_in_points = 0.0f;
                        }
                    }
                }
            }

            pugi::xml_node vertical_position_node = findDescendantByLocalName(anchor_node, "positionV");
            if (vertical_position_node) {
                box_information.relative_from_vertical =
                    vertical_position_node.attribute("relativeFrom").as_string("paragraph");
                pugi::xml_node offset_node = findDescendantByLocalName(vertical_position_node, "posOffset");
                if (offset_node) {
                    box_information.offset_y_in_points = offset_node.text().as_int() / 12700.0f;
                } else {
                    pugi::xml_node align_node = findDescendantByLocalName(vertical_position_node, "align");
                    if (align_node) {
                        box_information.align_vertical = toLowercaseAscii(align_node.text().as_string());
                        if (box_information.align_vertical == "top") {
                            box_information.offset_y_in_points = 0.0f;
                        }
                    }
                }
            }
        }

        pugi::xml_node body_properties_node = findDescendantByLocalName(drawing_node, "bodyPr");
        if (body_properties_node) {
            if (pugi::xml_attribute left_inset_attr = body_properties_node.attribute("lIns")) {
                box_information.inset_left_in_points =
                    std::max(0.0f, static_cast<float>(left_inset_attr.as_llong(0)) / 12700.0f);
            }
            if (pugi::xml_attribute right_inset_attr = body_properties_node.attribute("rIns")) {
                box_information.inset_right_in_points =
                    std::max(0.0f, static_cast<float>(right_inset_attr.as_llong(0)) / 12700.0f);
            }
            if (pugi::xml_attribute top_inset_attr = body_properties_node.attribute("tIns")) {
                box_information.inset_top_in_points =
                    std::max(0.0f, static_cast<float>(top_inset_attr.as_llong(0)) / 12700.0f);
            }
            if (pugi::xml_attribute bottom_inset_attr = body_properties_node.attribute("bIns")) {
                box_information.inset_bottom_in_points =
                    std::max(0.0f, static_cast<float>(bottom_inset_attr.as_llong(0)) / 12700.0f);
            }
        }
    }

    std::string getCustomXmlBoundValue(pugi::xml_node structured_document_tag_node, const DocxPackageContext& package_context) {
        pugi::xml_node properties_node = structured_document_tag_node.child("w:sdtPr");
        if (!properties_node) {
            properties_node = findDescendantByLocalName(structured_document_tag_node, "sdtPr");
        }
        if (!properties_node) {
            return "";
        }

        pugi::xml_node data_binding_node = properties_node.child("w:dataBinding");
        if (!data_binding_node) {
            data_binding_node = findDescendantByLocalName(properties_node, "dataBinding");
        }
        if (!data_binding_node) {
            return "";
        }

        std::string xpath_expression = data_binding_node.attribute("w:xpath").as_string();
        if (xpath_expression.empty()) {
            xpath_expression = data_binding_node.attribute("xpath").as_string();
        }
        if (xpath_expression.empty()) {
            return "";
        }

        std::string target_element_name = xpath_expression;
        const std::size_t last_slash_position = target_element_name.rfind('/');
        if (last_slash_position != std::string::npos) {
            target_element_name = target_element_name.substr(last_slash_position + 1);
        }
        const std::size_t bracket_position = target_element_name.find('[');
        if (bracket_position != std::string::npos) {
            target_element_name = target_element_name.substr(0, bracket_position);
        }
        const std::size_t colon_position = target_element_name.find(':');
        if (colon_position != std::string::npos) {
            target_element_name = target_element_name.substr(colon_position + 1);
        }

        if (target_element_name.empty()) {
            return "";
        }

        for (const auto& [cache_key, cached_xml_content] : package_context.xml_cache) {
            const std::string lowercase_key = toLowercaseAscii(cache_key);
            if ((lowercase_key.find("customxml") != std::string::npos ||
                 lowercase_key.find("item") != std::string::npos) &&
                lowercase_key.find(".xml") != std::string::npos &&
                lowercase_key.find(".rels") == std::string::npos) {
                pugi::xml_document custom_xml_document;
                if (custom_xml_document.load_string(cached_xml_content.c_str())) {
                    pugi::xml_node target_node = findDescendantByLocalName(custom_xml_document, target_element_name);
                    if (target_node) {
                        const std::string bound_text_value = target_node.text().as_string();
                        if (!bound_text_value.empty() && !isPlaceholderText(bound_text_value)) {
                            return bound_text_value;
                        }
                    }
                }
            }
        }
        return "";
    }

    void extractTextboxContent(
        pugi::xml_node textbox_content_node,
        ParagraphExtraction& extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& base_run_style,
        const std::map<std::string, std::string>& image_relationships,
        const DocxPackageContext& package_context,
        const CoreLogic::PageSetup& current_page_setup,
        const FloatingBoxInformation& box_information
    ) {
        if (!textbox_content_node) {
            return;
        }

        static int next_floating_textbox_group_id = 1;
        const int current_textbox_group_id = box_information.is_floating ? next_floating_textbox_group_id++ : 0;

        for (pugi::xml_node child_node = textbox_content_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            const std::string child_local_name = getLocalXmlName(child_node.name());

            if (child_local_name == "p") {
                CoreLogic::InputParagraph inner_paragraph;
                std::string paragraph_style_id;
                pugi::xml_node style_node = child_node.child("w:pPr").child("w:pStyle");
                if (style_node) {
                    paragraph_style_id = style_node.attribute("w:val").as_string();
                }

                styles_definition.applyParagraphStyleBase(inner_paragraph.paragraph_format, paragraph_style_id);
                inner_paragraph.paragraph_format.style_identifier =
                    styles_definition.resolveEffectiveParagraphStyleId(paragraph_style_id);
                inner_paragraph.paragraph_format.default_tab_stop_interval_in_points =
                    package_context.default_tab_stop_in_points;
                extractParagraphProperties(child_node, inner_paragraph);

                CoreLogic::InputTextRun inner_base_run;
                styles_definition.applyRunDefaults(inner_base_run, paragraph_style_id);

                ParagraphExtraction paragraph_extraction;
                extractRunsRecursive(
                    child_node,
                    paragraph_extraction,
                    styles_definition,
                    inner_base_run,
                    image_relationships,
                    package_context,
                    current_page_setup
                );
                inner_paragraph.text_runs = std::move(paragraph_extraction.text_runs);

                if (box_information.is_floating) {
                    inner_paragraph.text_runs.erase(
                        std::remove_if(
                            inner_paragraph.text_runs.begin(),
                            inner_paragraph.text_runs.end(),
                            isInlinePageBreakMarkerRun
                        ),
                        inner_paragraph.text_runs.end()
                    );
                }

                if (!inner_paragraph.text_runs.empty()) {
                    if (box_information.is_floating) {
                        inner_paragraph.paragraph_format.extension_attributes["is_floating_textbox"] = true;
                        inner_paragraph.paragraph_format.extension_attributes["floating_textbox_group_id"] =
                            current_textbox_group_id;
                        inner_paragraph.paragraph_format.extension_attributes["floating_offset_x_in_points"] =
                            box_information.offset_x_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_offset_y_in_points"] =
                            box_information.offset_y_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_width_in_points"] =
                            box_information.width_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_height_in_points"] =
                            box_information.height_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_relative_from_horizontal"] =
                            box_information.relative_from_horizontal;
                        inner_paragraph.paragraph_format.extension_attributes["floating_relative_from_vertical"] =
                            box_information.relative_from_vertical;
                        inner_paragraph.paragraph_format.extension_attributes["floating_inset_left_in_points"] =
                            box_information.inset_left_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_inset_right_in_points"] =
                            box_information.inset_right_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_inset_top_in_points"] =
                            box_information.inset_top_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_inset_bottom_in_points"] =
                            box_information.inset_bottom_in_points;
                        inner_paragraph.paragraph_format.extension_attributes["floating_align_horizontal"] =
                            box_information.align_horizontal;
                        inner_paragraph.paragraph_format.extension_attributes["floating_align_vertical"] =
                            box_information.align_vertical;

                        extraction.floating_paragraphs.push_back(std::move(inner_paragraph));
                    } else {
                        for (const CoreLogic::InputTextRun& extracted_run : inner_paragraph.text_runs) {
                            if (!isPlaceholderText(extracted_run.text_content)) {
                                extraction.text_runs.push_back(extracted_run);
                            }
                        }
                    }
                }
            } else {
                ParagraphExtraction generic_extraction;
                extractRunsRecursive(
                    child_node,
                    generic_extraction,
                    styles_definition,
                    base_run_style,
                    image_relationships,
                    package_context,
                    current_page_setup
                );
                for (const CoreLogic::InputTextRun& extracted_run : generic_extraction.text_runs) {
                    if (!isPlaceholderText(extracted_run.text_content)) {
                        extraction.text_runs.push_back(extracted_run);
                    }
                }
            }
        }
    }

    void processDrawingNode(
        pugi::xml_node drawing_node,
        ParagraphExtraction& extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& current_run,
        const std::map<std::string, std::string>& image_relationships,
        const DocxPackageContext& package_context,
        const CoreLogic::PageSetup& current_page_setup
    ) {
        if (!drawing_node) {
            return;
        }

        FloatingBoxInformation box_information;
        parseDrawingMarkupGeometry(drawing_node, box_information);

        pugi::xml_node blip_node = findDescendantByLocalName(drawing_node, "blip");
        if (blip_node) {
            std::string relationship_id = blip_node.attribute("r:embed").as_string();
            if (relationship_id.empty()) {
                relationship_id = blip_node.attribute("embed").as_string();
            }
            const auto relationship_iterator = image_relationships.find(relationship_id);
            if (relationship_iterator != image_relationships.end()) {
                CoreLogic::InputImage image;
                image.image_file_path = resolveRelationshipTargetPath(
                    package_context.package_root_directory,
                    package_context.content_directory,
                    relationship_iterator->second
                ).string();
                image.width_in_points = box_information.width_in_points;
                image.height_in_points = box_information.height_in_points;
                image.is_floating = box_information.is_floating;
                image.offset_x_in_points = box_information.offset_x_in_points;
                image.offset_y_in_points = box_information.offset_y_in_points;
                image.rotation_degrees = box_information.rotation_degrees;
                extraction.images.push_back(std::move(image));
            }
        }

        pugi::xml_node textbox_node = findDescendantByLocalName(drawing_node, "txbxContent");
        if (textbox_node) {
            extractTextboxContent(
                textbox_node,
                extraction,
                styles_definition,
                current_run,
                image_relationships,
                package_context,
                current_page_setup,
                box_information
            );
        }
    }

    void processPictureNode(
        pugi::xml_node picture_node,
        ParagraphExtraction& extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& current_run,
        const std::map<std::string, std::string>& image_relationships,
        const DocxPackageContext& package_context,
        const CoreLogic::PageSetup& current_page_setup
    ) {
        if (!picture_node) {
            return;
        }

        FloatingBoxInformation box_information;
        pugi::xml_node shape_node = findDescendantByLocalName(picture_node, "shape");
        if (!shape_node) {
            shape_node = findDescendantByLocalName(picture_node, "rect");
        }
        pugi::xml_node vml_textbox_node = findDescendantByLocalName(picture_node, "textbox");
        parseVmlShapeGeometry(shape_node, vml_textbox_node, box_information);

        pugi::xml_node image_data_node = findDescendantByLocalName(picture_node, "imagedata");
        if (image_data_node) {
            std::string relationship_id = image_data_node.attribute("r:id").as_string();
            if (relationship_id.empty()) {
                relationship_id = image_data_node.attribute("id").as_string();
            }
            const auto relationship_iterator = image_relationships.find(relationship_id);
            if (relationship_iterator != image_relationships.end()) {
                CoreLogic::InputImage image;
                image.image_file_path = resolveRelationshipTargetPath(
                    package_context.package_root_directory,
                    package_context.content_directory,
                    relationship_iterator->second
                ).string();
                image.width_in_points = box_information.width_in_points;
                image.height_in_points = box_information.height_in_points;
                image.is_floating = box_information.is_floating;
                image.offset_x_in_points = box_information.offset_x_in_points;
                image.offset_y_in_points = box_information.offset_y_in_points;
                image.rotation_degrees = box_information.rotation_degrees;
                extraction.images.push_back(std::move(image));
            }
        }

        pugi::xml_node textbox_content_node = findDescendantByLocalName(picture_node, "txbxContent");
        if (textbox_content_node) {
            extractTextboxContent(
                textbox_content_node,
                extraction,
                styles_definition,
                current_run,
                image_relationships,
                package_context,
                current_page_setup,
                box_information
            );
        }
    }

    void processRunNode(
        pugi::xml_node run_node,
        ParagraphExtraction& extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& base_run_style,
        const std::map<std::string, std::string>& image_relationships,
        const DocxPackageContext& package_context,
        const CoreLogic::PageSetup& current_page_setup,
        CoreLogic::DynamicFieldType active_field_type,
        const std::string& active_field_instruction,
        bool is_inside_toc_hyperlink
    ) {
        if (run_node.child("w:footnoteReference") || run_node.child("w:endnoteReference")) {
            return;
        }

        pugi::xml_node run_properties_node = run_node.child("w:rPr");
        if (run_properties_node && run_properties_node.child("w:vanish")) {
            return;
        }

        CoreLogic::InputTextRun current_run = base_run_style;
        if (run_properties_node && run_properties_node.child("w:rStyle")) {
            const std::string character_style_id =
                run_properties_node.child("w:rStyle").attribute("w:val").as_string();
            styles_definition.applyCharacterStyleBase(
                current_run,
                character_style_id
            );
            if (is_inside_toc_hyperlink &&
                styles_definition.isCharacterStyleOrAncestorNamed(character_style_id, "hyperlink")) {
                current_run.text_color = base_run_style.text_color;
                current_run.is_underline = base_run_style.is_underline;
                current_run.underline_style = base_run_style.underline_style;
            }
        }
        parseRunProperties(run_properties_node, current_run, styles_definition.themeFonts());

        std::vector<pugi::xml_node> drawing_nodes;
        std::vector<pugi::xml_node> picture_nodes;

        std::function<void(pugi::xml_node)> collectEmbeddedShapes = [&](pugi::xml_node parent_node) {
            for (pugi::xml_node child_node = parent_node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                const std::string child_local_name = getLocalXmlName(child_node.name());
                if (child_local_name == "AlternateContent") {
                    pugi::xml_node choice_node = child_node.child("mc:Choice");
                    if (!choice_node) {
                        choice_node = findDescendantByLocalName(child_node, "Choice");
                    }
                    if (choice_node) {
                        collectEmbeddedShapes(choice_node);
                    } else {
                        pugi::xml_node fallback_node = child_node.child("mc:Fallback");
                        if (!fallback_node) {
                            fallback_node = findDescendantByLocalName(child_node, "Fallback");
                        }
                        if (fallback_node) {
                            collectEmbeddedShapes(fallback_node);
                        }
                    }
                } else if (child_local_name == "drawing") {
                    drawing_nodes.push_back(child_node);
                } else if (child_local_name == "pict") {
                    picture_nodes.push_back(child_node);
                } else if (child_local_name != "t" && child_local_name != "rPr" && child_local_name != "br" &&
                           child_local_name != "tab" && child_local_name != "sym" && child_local_name != "cr" &&
                           child_local_name != "noBreakHyphen" && child_local_name != "instrText" &&
                           child_local_name != "fldChar") {
                    collectEmbeddedShapes(child_node);
                }
            }
        };

        collectEmbeddedShapes(run_node);

        for (pugi::xml_node drawing_node : drawing_nodes) {
            processDrawingNode(
                drawing_node,
                extraction,
                styles_definition,
                current_run,
                image_relationships,
                package_context,
                current_page_setup
            );
        }

        for (pugi::xml_node picture_node : picture_nodes) {
            processPictureNode(
                picture_node,
                extraction,
                styles_definition,
                current_run,
                image_relationships,
                package_context,
                current_page_setup
            );
        }

        for (pugi::xml_node child_node = run_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            const std::string node_local_name = getLocalXmlName(child_node.name());
            CoreLogic::InputTextRun run_piece = current_run;
            run_piece.dynamic_field_type = active_field_type;
            if (active_field_type != CoreLogic::DynamicFieldType::None) {
                run_piece.dynamic_field_instruction = active_field_instruction;
            }

            if (node_local_name == "t") {
                const std::string raw_text = child_node.text().as_string();
                if (raw_text.empty() || isPlaceholderText(raw_text)) {
                    continue;
                }
                const LegacySymbolNormalizationResult normalized_text =
                    normalize_legacy_symbol_utf8_text(raw_text, run_piece.font_family);
                run_piece.text_content = normalized_text.normalized_utf8_text;
                if (normalized_text.did_remap_any_symbol) {
                    run_piece.font_family = base_run_style.font_family;
                }
                extraction.text_runs.push_back(std::move(run_piece));
            } else if (node_local_name == "cr") {
                run_piece.text_content = "\n";
                extraction.text_runs.push_back(std::move(run_piece));
            } else if (node_local_name == "noBreakHyphen") {
                run_piece.text_content = "\xE2\x80\x91";
                extraction.text_runs.push_back(std::move(run_piece));
            } else if (node_local_name == "sym") {
                const std::string symbol_font_family = child_node.attribute("w:font").as_string();
                const std::string hexadecimal_code = child_node.attribute("w:char").as_string();
                if (!hexadecimal_code.empty()) {
                    try {
                        const std::uint32_t raw_code_point =
                            static_cast<std::uint32_t>(std::strtoul(hexadecimal_code.c_str(), nullptr, 16));
                        const std::uint32_t mapped_code_point =
                            map_legacy_symbol_code_point(
                                identify_legacy_symbol_font_family(symbol_font_family),
                                raw_code_point,
                                true
                            );
                        if (mapped_code_point == raw_code_point && !symbol_font_family.empty()) {
                            run_piece.font_family = symbol_font_family;
                        }
                        std::string symbol_utf8_text;
                        appendUtf8CodePoint(mapped_code_point, symbol_utf8_text);
                        run_piece.text_content = std::move(symbol_utf8_text);
                        extraction.text_runs.push_back(std::move(run_piece));
                    } catch (...) {
                    }
                }
            } else if (node_local_name == "br") {
                if (child_node.attribute("w:type").as_string() == std::string("page") ||
                    child_node.attribute("type").as_string() == std::string("page")) {
                    CoreLogic::InputTextRun page_break_marker_run = current_run;
                    page_break_marker_run.text_content.clear();
                    page_break_marker_run.dynamic_field_type = CoreLogic::DynamicFieldType::None;
                    page_break_marker_run.dynamic_field_instruction.clear();
                    page_break_marker_run.extension_attributes["is_inline_page_break"] = true;
                    extraction.text_runs.push_back(std::move(page_break_marker_run));
                    continue;
                }
                run_piece.text_content = "\n";
                extraction.text_runs.push_back(std::move(run_piece));
            } else if (node_local_name == "tab") {
                run_piece.text_content = "\t";
                extraction.text_runs.push_back(std::move(run_piece));
            }
        }
    }

    void extractRunsRecursiveImplementation(
        pugi::xml_node node,
        ParagraphExtraction& extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& base_run_style,
        const std::map<std::string, std::string>& image_relationships,
        const DocxPackageContext& package_context,
        const CoreLogic::PageSetup& current_page_setup,
        std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment,
        const std::string& paragraph_style_id,
        bool is_inside_toc_hyperlink,
        CoreLogic::DynamicFieldType inherited_field_type,
        const std::string& inherited_field_instruction,
        DynamicFieldState& field_state
    ) {
        if (!node) {
            return;
        }

        const std::string node_local_name = getLocalXmlName(node.name());

        if (node_local_name == "hyperlink") {
            std::string anchor_name = node.attribute("w:anchor").as_string();
            if (anchor_name.empty()) {
                anchor_name = node.attribute("anchor").as_string();
            }
            std::string relationship_id = node.attribute("r:id").as_string();
            if (relationship_id.empty()) {
                relationship_id = node.attribute("id").as_string();
            }

            const bool is_toc_paragraph_style =
                styles_definition.isParagraphStyleOrAncestorToc(paragraph_style_id);
            const bool is_toc_anchor = anchor_name.rfind("_Toc", 0) == 0;
            const bool child_is_toc_hyperlink =
                is_inside_toc_hyperlink ||
                (relationship_id.empty() && (is_toc_anchor || is_toc_paragraph_style));

            for (pugi::xml_node child_node = node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                extractRunsRecursiveImplementation(
                    child_node,
                    extraction,
                    styles_definition,
                    base_run_style,
                    image_relationships,
                    package_context,
                    current_page_setup,
                    explicit_paragraph_alignment,
                    paragraph_style_id,
                    child_is_toc_hyperlink,
                    inherited_field_type,
                    inherited_field_instruction,
                    field_state
                );
            }
            return;
        }

        if (node_local_name == "fldSimple") {
            std::string instruction_text = node.attribute("w:instr").as_string();
            if (instruction_text.empty()) {
                instruction_text = node.attribute("instr").as_string();
            }
            const CoreLogic::DynamicFieldType simple_field_type =
                parseDynamicFieldTypeFromInstruction(instruction_text);
            const CoreLogic::DynamicFieldType effective_simple_type =
                (simple_field_type != CoreLogic::DynamicFieldType::None) ? simple_field_type : inherited_field_type;
            const std::string effective_instruction =
                (simple_field_type != CoreLogic::DynamicFieldType::None) ? instruction_text : inherited_field_instruction;

            const std::size_t run_count_before_simple_field = extraction.text_runs.size();

            for (pugi::xml_node child_node = node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                extractRunsRecursiveImplementation(
                    child_node,
                    extraction,
                    styles_definition,
                    base_run_style,
                    image_relationships,
                    package_context,
                    current_page_setup,
                    explicit_paragraph_alignment,
                    paragraph_style_id,
                    is_inside_toc_hyperlink,
                    effective_simple_type,
                    effective_instruction,
                    field_state
                );
            }

            if (extraction.text_runs.size() == run_count_before_simple_field &&
                effective_simple_type != CoreLogic::DynamicFieldType::None) {
                CoreLogic::InputTextRun simple_field_run = base_run_style;
                pugi::xml_node inner_run_properties = findDescendantByLocalName(node, "rPr");
                if (inner_run_properties) {
                    pugi::xml_node run_style_node = inner_run_properties.child("w:rStyle");
                    if (run_style_node) {
                        styles_definition.applyCharacterStyleBase(
                            simple_field_run,
                            run_style_node.attribute("w:val").as_string()
                        );
                    }
                    parseRunProperties(inner_run_properties, simple_field_run, styles_definition.themeFonts());
                }
                simple_field_run.text_content = "1";
                simple_field_run.dynamic_field_type = effective_simple_type;
                simple_field_run.dynamic_field_instruction = effective_instruction;
                extraction.text_runs.push_back(std::move(simple_field_run));
            }
            return;
        }

        if (node_local_name == "instrText" || node_local_name == "fldChar") {
            return;
        }

        if (node_local_name == "oMathPara") {
            appendOmmlMathParagraphRuns(
                node,
                extraction,
                styles_definition,
                base_run_style,
                package_context,
                explicit_paragraph_alignment,
                inherited_field_type,
                inherited_field_instruction
            );
            return;
        }

        if (node_local_name == "oMath") {
            appendOmmlInlineMathRun(
                node,
                extraction,
                styles_definition,
                base_run_style,
                package_context,
                inherited_field_type,
                inherited_field_instruction
            );
            return;
        }

        if (node_local_name == "r") {
            const FieldCharacterInformation field_character_info = getFieldCharacterInformation(node);
            if (field_character_info.has_field_character) {
                if (field_character_info.field_character_type == "begin") {
                    field_state.is_inside_complex_field = true;
                    field_state.accumulated_instruction.clear();
                    field_state.current_field_type = CoreLogic::DynamicFieldType::None;
                } else if (field_character_info.field_character_type == "separate") {
                    field_state.current_field_type =
                        parseDynamicFieldTypeFromInstruction(field_state.accumulated_instruction);
                } else if (field_character_info.field_character_type == "end") {
                    field_state.is_inside_complex_field = false;
                    field_state.accumulated_instruction.clear();
                    field_state.current_field_type = CoreLogic::DynamicFieldType::None;
                }
            }

            const std::string instruction_chunk = getFieldInstructionText(node);
            if (!instruction_chunk.empty() && field_state.is_inside_complex_field) {
                field_state.accumulated_instruction += instruction_chunk;
                field_state.current_field_type =
                    parseDynamicFieldTypeFromInstruction(field_state.accumulated_instruction);
            }

            CoreLogic::DynamicFieldType effective_field_type =
                (inherited_field_type != CoreLogic::DynamicFieldType::None)
                    ? inherited_field_type
                    : field_state.current_field_type;
            std::string effective_field_instruction =
                (inherited_field_type != CoreLogic::DynamicFieldType::None)
                    ? inherited_field_instruction
                    : field_state.accumulated_instruction;

            if (effective_field_type == CoreLogic::DynamicFieldType::None &&
                field_state.is_inside_complex_field &&
                !field_state.accumulated_instruction.empty()) {
                effective_field_type =
                    parseDynamicFieldTypeFromInstruction(field_state.accumulated_instruction);
                field_state.current_field_type = effective_field_type;
                effective_field_instruction = field_state.accumulated_instruction;
            }

            processRunNode(
                node,
                extraction,
                styles_definition,
                base_run_style,
                image_relationships,
                package_context,
                current_page_setup,
                effective_field_type,
                effective_field_instruction,
                is_inside_toc_hyperlink
            );
            return;
        }

        if (node_local_name == "AlternateContent") {
            pugi::xml_node choice_node = node.child("mc:Choice");
            if (!choice_node) {
                choice_node = findDescendantByLocalName(node, "Choice");
            }
            if (choice_node) {
                extractRunsRecursiveImplementation(
                    choice_node,
                    extraction,
                    styles_definition,
                    base_run_style,
                    image_relationships,
                    package_context,
                    current_page_setup,
                    explicit_paragraph_alignment,
                    paragraph_style_id,
                    is_inside_toc_hyperlink,
                    inherited_field_type,
                    inherited_field_instruction,
                    field_state
                );
                return;
            }
            pugi::xml_node fallback_node = node.child("mc:Fallback");
            if (!fallback_node) {
                fallback_node = findDescendantByLocalName(node, "Fallback");
            }
            if (fallback_node) {
                extractRunsRecursiveImplementation(
                    fallback_node,
                    extraction,
                    styles_definition,
                    base_run_style,
                    image_relationships,
                    package_context,
                    current_page_setup,
                    explicit_paragraph_alignment,
                    paragraph_style_id,
                    is_inside_toc_hyperlink,
                    inherited_field_type,
                    inherited_field_instruction,
                    field_state
                );
                return;
            }
        }

        if (node_local_name == "sdt") {
            pugi::xml_node properties_node = node.child("w:sdtPr");
            if (!properties_node) {
                properties_node = findDescendantByLocalName(node, "sdtPr");
            }

            pugi::xml_node checkbox_node = {};
            if (properties_node) {
                checkbox_node = properties_node.child("w14:checkbox");
                if (!checkbox_node) {
                    checkbox_node = findDescendantByLocalName(properties_node, "checkbox");
                }
            }

            if (checkbox_node) {
                bool is_checkbox_checked = false;
                if (pugi::xml_node checked_node = findDescendantByLocalName(checkbox_node, "checked")) {
                    std::string checked_value = checked_node.attribute("w14:val").as_string();
                    if (checked_value.empty()) {
                        checked_value = checked_node.attribute("val").as_string();
                    }
                    const std::string lowercase_checked = toLowercaseAscii(checked_value);
                    is_checkbox_checked = (lowercase_checked == "1" || lowercase_checked == "true");
                }

                auto read_checkbox_state = [&](const char* element_local_name, const std::string& default_hex_code) {
                    std::pair<std::string, std::string> state_pair { default_hex_code, "" };
                    if (pugi::xml_node state_node = findDescendantByLocalName(checkbox_node, element_local_name)) {
                        std::string hex_value = state_node.attribute("w14:val").as_string();
                        if (hex_value.empty()) {
                            hex_value = state_node.attribute("val").as_string();
                        }
                        if (!hex_value.empty()) {
                            state_pair.first = hex_value;
                        }
                        std::string state_font = state_node.attribute("w14:font").as_string();
                        if (state_font.empty()) {
                            state_font = state_node.attribute("font").as_string();
                        }
                        state_pair.second = state_font;
                    }
                    return state_pair;
                };

                const auto checked_state_pair = read_checkbox_state("checkedState", "2612");
                const auto unchecked_state_pair = read_checkbox_state("uncheckedState", "2610");
                const std::pair<std::string, std::string>& active_state_pair =
                    is_checkbox_checked ? checked_state_pair : unchecked_state_pair;

                char* parse_end_pointer = nullptr;
                std::uint32_t raw_code_point = static_cast<std::uint32_t>(
                    std::strtoul(active_state_pair.first.c_str(), &parse_end_pointer, 16)
                );
                if (parse_end_pointer == active_state_pair.first.c_str()) {
                    raw_code_point = is_checkbox_checked ? 0x2612U : 0x2610U;
                }

                const std::uint32_t mapped_code_point = map_legacy_symbol_code_point(
                    identify_legacy_symbol_font_family(active_state_pair.second),
                    raw_code_point,
                    true
                );

                CoreLogic::InputTextRun checkbox_run = base_run_style;
                if (properties_node) {
                    pugi::xml_node sdt_run_properties = properties_node.child("w:rPr");
                    if (!sdt_run_properties) {
                        sdt_run_properties = findDescendantByLocalName(properties_node, "rPr");
                    }
                    if (sdt_run_properties) {
                        parseRunProperties(sdt_run_properties, checkbox_run, styles_definition.themeFonts());
                    }
                }

                const std::string body_font_after_sdt_pr =
                    (identify_legacy_symbol_font_family(checkbox_run.font_family) == LegacySymbolFontFamily::None &&
                     !checkbox_run.font_family.empty())
                        ? checkbox_run.font_family
                        : base_run_style.font_family;

                pugi::xml_node content_node = node.child("w:sdtContent");
                if (!content_node) {
                    content_node = findDescendantByLocalName(node, "sdtContent");
                }
                if (content_node) {
                    pugi::xml_node first_run_node = findDescendantByLocalName(content_node, "r");
                    if (first_run_node) {
                        pugi::xml_node content_run_properties = first_run_node.child("w:rPr");
                        if (!content_run_properties) {
                            content_run_properties = findDescendantByLocalName(first_run_node, "rPr");
                        }
                        if (content_run_properties) {
                            parseRunProperties(content_run_properties, checkbox_run, styles_definition.themeFonts());
                        }
                    }
                }

                if (mapped_code_point == raw_code_point) {
                    if (!active_state_pair.second.empty()) {
                        checkbox_run.font_family = active_state_pair.second;
                    }
                } else {
                    checkbox_run.font_family = body_font_after_sdt_pr;
                }

                std::string checkbox_utf8_text;
                appendUtf8CodePoint(mapped_code_point, checkbox_utf8_text);
                checkbox_run.text_content = std::move(checkbox_utf8_text);
                checkbox_run.dynamic_field_type = inherited_field_type;
                checkbox_run.dynamic_field_instruction = inherited_field_instruction;
                extraction.text_runs.push_back(std::move(checkbox_run));
                return;
            }

            bool is_showing_placeholder = false;
            if (properties_node) {
                pugi::xml_node showing_placeholder_node = properties_node.child("w:showingPlcHdr");
                if (!showing_placeholder_node) {
                    showing_placeholder_node = findDescendantByLocalName(properties_node, "showingPlcHdr");
                }
                if (showing_placeholder_node) {
                    is_showing_placeholder = true;
                }
            }

            const std::string bound_value = getCustomXmlBoundValue(node, package_context);
            if (!bound_value.empty() && !isPlaceholderText(bound_value)) {
                CoreLogic::InputTextRun bound_run = base_run_style;
                pugi::xml_node content_node = node.child("w:sdtContent");
                if (!content_node) {
                    content_node = findDescendantByLocalName(node, "sdtContent");
                }
                if (content_node) {
                    pugi::xml_node inner_run_properties = findDescendantByLocalName(content_node, "rPr");
                    if (inner_run_properties) {
                        parseRunProperties(inner_run_properties, bound_run, styles_definition.themeFonts());
                    }
                }
                bound_run.text_content = bound_value;
                bound_run.dynamic_field_type = inherited_field_type;
                bound_run.dynamic_field_instruction = inherited_field_instruction;
                extraction.text_runs.push_back(std::move(bound_run));
                return;
            }

            pugi::xml_node content_node = node.child("w:sdtContent");
            if (!content_node) {
                content_node = findDescendantByLocalName(node, "sdtContent");
            }
            if (content_node && !is_showing_placeholder) {
                ParagraphExtraction nested_extraction;
                for (pugi::xml_node child_node = content_node.first_child();
                     child_node;
                     child_node = child_node.next_sibling()) {
                    extractRunsRecursiveImplementation(
                        child_node,
                        nested_extraction,
                        styles_definition,
                        base_run_style,
                        image_relationships,
                        package_context,
                        current_page_setup,
                        explicit_paragraph_alignment,
                        paragraph_style_id,
                        is_inside_toc_hyperlink,
                        inherited_field_type,
                        inherited_field_instruction,
                        field_state
                    );
                }
                for (const CoreLogic::InputTextRun& extracted_run : nested_extraction.text_runs) {
                    if (!isPlaceholderText(extracted_run.text_content)) {
                        extraction.text_runs.push_back(extracted_run);
                    }
                }
                for (const CoreLogic::InputImage& extracted_image : nested_extraction.images) {
                    extraction.images.push_back(extracted_image);
                }
                for (CoreLogic::InputParagraph& extracted_floating : nested_extraction.floating_paragraphs) {
                    extraction.floating_paragraphs.push_back(std::move(extracted_floating));
                }
                if (nested_extraction.contains_page_break) {
                    extraction.contains_page_break = true;
                }
            }
            return;
        }

        for (pugi::xml_node child_node = node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            extractRunsRecursiveImplementation(
                child_node,
                extraction,
                styles_definition,
                base_run_style,
                image_relationships,
                package_context,
                current_page_setup,
                explicit_paragraph_alignment,
                paragraph_style_id,
                is_inside_toc_hyperlink,
                inherited_field_type,
                inherited_field_instruction,
                field_state
            );
        }
    }

} // namespace

void extractRunsRecursive(
    pugi::xml_node node,
    ParagraphExtraction& extraction,
    const StylesDefinition& styles_definition,
    const CoreLogic::InputTextRun& base_run_style,
    const std::map<std::string, std::string>& image_relationships,
    const DocxPackageContext& package_context,
    const CoreLogic::PageSetup& current_page_setup
) {
    std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment;
    std::string paragraph_style_id;

    if (node && getLocalXmlName(node.name()) == "p") {
        for (pugi::xml_node child_node = node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalXmlName(child_node.name()) != "pPr") {
                continue;
            }
            for (pugi::xml_node property_node = child_node.first_child();
                 property_node;
                 property_node = property_node.next_sibling()) {
                const std::string property_name = getLocalXmlName(property_node.name());
                if (property_name == "pStyle") {
                    paragraph_style_id = property_node.attribute("w:val").as_string();
                    if (paragraph_style_id.empty()) {
                        paragraph_style_id = property_node.attribute("val").as_string();
                    }
                } else if (property_name == "jc") {
                    std::string alignment_value = property_node.attribute("w:val").as_string();
                    if (alignment_value.empty()) {
                        alignment_value = property_node.attribute("val").as_string();
                    }
                    const std::string lowercase_alignment = toLowercaseAscii(alignment_value);
                    if (lowercase_alignment == "left" || lowercase_alignment == "start") {
                        explicit_paragraph_alignment = CoreLogic::ParagraphFormat::AlignmentType::Left;
                    } else if (lowercase_alignment == "right" || lowercase_alignment == "end") {
                        explicit_paragraph_alignment = CoreLogic::ParagraphFormat::AlignmentType::Right;
                    } else if (lowercase_alignment == "center") {
                        explicit_paragraph_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
                    }
                }
            }
        }
    }

    DynamicFieldState field_state;
    extractRunsRecursiveImplementation(
        node,
        extraction,
        styles_definition,
        base_run_style,
        image_relationships,
        package_context,
        current_page_setup,
        explicit_paragraph_alignment,
        paragraph_style_id,
        false,
        CoreLogic::DynamicFieldType::None,
        "",
        field_state
    );

    finalizeOmmlParagraphRuns(
        extraction,
        package_context,
        explicit_paragraph_alignment
    );
}

} // namespace internal
} // namespace DocumentReaders