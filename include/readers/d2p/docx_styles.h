#pragma once

#include <pugixml.hpp>
#include <string>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void parseRunProperties(pugi::xml_node run_properties,
                        CoreLogic::InputTextRun& run,
                        const ThemeFonts& theme);

void parseParagraphPropertiesInto(pugi::xml_node paragraph_properties,
                                  CoreLogic::ParagraphFormat& format);

void extractParagraphProperties(pugi::xml_node paragraph_node,
                                CoreLogic::InputParagraph& paragraph);

} // namespace internal
} // namespace DocumentReaders