#pragma once

#include <pugixml.hpp>
#include <string>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void parseRunProperties(pugi::xml_node rPr, CoreLogic::InputTextRun& run, const ThemeFonts& theme);
void parseParagraphPropertiesInto(pugi::xml_node pPr, CoreLogic::ParagraphFormat& format);
void extractParagraphProperties(pugi::xml_node p_node, CoreLogic::InputParagraph& para);

} // namespace internal
} // namespace DocumentReaders