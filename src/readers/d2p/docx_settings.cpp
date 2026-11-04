#include "readers/d2p/docx_settings.h"
#include <string>

namespace DocumentReaders {
namespace internal {

void DocumentSettings::load(const std::string& settings_xml_content) {
    if (settings_xml_content.empty()) return;

    pugi::xml_document doc;
    if (!doc.load_string(settings_xml_content.c_str())) return;

    pugi::xml_node settings_node = doc.child("w:settings");
    if (!settings_node) {
        for (pugi::xml_node child = doc.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            if (name.find("settings") != std::string::npos) {
                settings_node = child;
                break;
            }
        }
    }
    if (!settings_node) return;

    // Parse <w:defaultTabStop w:val="720"/>
    pugi::xml_node default_tab_stop_node = settings_node.child("w:defaultTabStop");
    if (!default_tab_stop_node) {
        for (pugi::xml_node child = settings_node.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            if (name.find("defaultTabStop") != std::string::npos) {
                default_tab_stop_node = child;
                break;
            }
        }
    }
    if (default_tab_stop_node) {
        int twips = default_tab_stop_node.attribute("w:val").as_int(720);
        if (twips <= 0) twips = default_tab_stop_node.attribute("val").as_int(720);
        default_tab_stop_in_points = twips / 20.0f;
    }

    // Parse <w:evenAndOddHeaders/>
    pugi::xml_node even_and_odd_node = settings_node.child("w:evenAndOddHeaders");
    if (!even_and_odd_node) {
        for (pugi::xml_node child = settings_node.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            if (name.find("evenAndOddHeaders") != std::string::npos) {
                even_and_odd_node = child;
                break;
            }
        }
    }
    if (even_and_odd_node) {
        pugi::xml_attribute val_attr = even_and_odd_node.attribute("w:val");
        if (!val_attr) val_attr = even_and_odd_node.attribute("val");
        if (!val_attr) {
            even_and_odd_headers = true; // Presence of tag without val attribute defaults to true
        } else {
            std::string val = val_attr.as_string();
            even_and_odd_headers = !(val == "0" || val == "false" || val == "off");
        }
    }
}

} // namespace internal
} // namespace DocumentReaders