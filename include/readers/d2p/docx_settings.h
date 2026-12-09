#pragma once

#include <pugixml.hpp>
#include <string>

namespace DocumentReaders {
namespace internal {

    // ===================================================================
    // GLOBAL DOCUMENT SETTINGS (word/settings.xml)
    // ===================================================================
    struct DocumentSettings {
        float default_tab_stop_in_points = 36.0f; // Default OpenXML value: 720 twips = 36.0 pt
        bool even_and_odd_headers = false;
        std::string default_math_font_family = "";
        std::string default_math_justification = "centerGroup";
        std::string integral_limit_location = "subSup";
        std::string nary_limit_location = "undOvr";

        void load(const std::string& settings_xml_content);
    };

} // namespace internal
} // namespace DocumentReaders