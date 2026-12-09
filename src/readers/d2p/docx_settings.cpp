#include "readers/d2p/docx_settings.h"
#include <string>

namespace DocumentReaders {
namespace internal {

namespace {

    std::string extractLocalElementName(const char* qualified_element_name) {
        if (qualified_element_name == nullptr) {
            return "";
        }
        const std::string full_element_name(qualified_element_name);
        const std::size_t colon_position = full_element_name.find(':');
        return (colon_position != std::string::npos)
            ? full_element_name.substr(colon_position + 1)
            : full_element_name;
    }

    pugi::xml_node findDirectChildByLocalElementName(
        pugi::xml_node parent_element_node,
        const std::string& target_local_name
    ) {
        for (pugi::xml_node child_element_node = parent_element_node.first_child();
             child_element_node;
             child_element_node = child_element_node.next_sibling()) {
            if (extractLocalElementName(child_element_node.name()) == target_local_name) {
                return child_element_node;
            }
        }
        return {};
    }

    std::string readOmmlSettingValAttribute(
        pugi::xml_node parent_node,
        const std::string& child_local_name,
        const std::string& fallback_value
    ) {
        pugi::xml_node child_node = findDirectChildByLocalElementName(parent_node, child_local_name);
        if (!child_node) {
            return fallback_value;
        }
        std::string attribute_value = child_node.attribute("m:val").as_string();
        if (attribute_value.empty()) {
            attribute_value = child_node.attribute("w:val").as_string();
        }
        if (attribute_value.empty()) {
            attribute_value = child_node.attribute("val").as_string();
        }
        return attribute_value.empty() ? fallback_value : attribute_value;
    }

} // namespace

void DocumentSettings::load(const std::string& settings_xml_content) {
    if (settings_xml_content.empty()) return;

    pugi::xml_document xml_document;
    if (!xml_document.load_string(settings_xml_content.c_str())) return;

    pugi::xml_node settings_node = xml_document.child("w:settings");
    if (!settings_node) {
        for (pugi::xml_node child_node = xml_document.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (extractLocalElementName(child_node.name()) == "settings") {
                settings_node = child_node;
                break;
            }
        }
    }
    if (!settings_node) return;

    // Parse <w:defaultTabStop w:val="720"/>
    pugi::xml_node default_tab_stop_node = findDirectChildByLocalElementName(settings_node, "defaultTabStop");
    if (default_tab_stop_node) {
        int twips_value = default_tab_stop_node.attribute("w:val").as_int(720);
        if (twips_value <= 0) {
            twips_value = default_tab_stop_node.attribute("val").as_int(720);
        }
        default_tab_stop_in_points = static_cast<float>(twips_value) / 20.0f;
    }

    // Parse <w:evenAndOddHeaders/>
    pugi::xml_node even_and_odd_node = findDirectChildByLocalElementName(settings_node, "evenAndOddHeaders");
    if (even_and_odd_node) {
        pugi::xml_attribute value_attribute = even_and_odd_node.attribute("w:val");
        if (!value_attribute) {
            value_attribute = even_and_odd_node.attribute("val");
        }
        if (!value_attribute) {
            even_and_odd_headers = true;
        } else {
            const std::string attribute_text = value_attribute.as_string();
            even_and_odd_headers = !(attribute_text == "0" || attribute_text == "false" || attribute_text == "off");
        }
    }

    // Parse <m:mathPr>
    pugi::xml_node math_properties_node = findDirectChildByLocalElementName(settings_node, "mathPr");
    if (math_properties_node) {
        default_math_font_family = readOmmlSettingValAttribute(math_properties_node, "mathFont", "");
        default_math_justification = readOmmlSettingValAttribute(math_properties_node, "defJc", "centerGroup");
        integral_limit_location = readOmmlSettingValAttribute(math_properties_node, "intLim", "subSup");
        nary_limit_location = readOmmlSettingValAttribute(math_properties_node, "naryLim", "undOvr");
    }
}

} // namespace internal
} // namespace DocumentReaders