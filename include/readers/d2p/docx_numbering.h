#pragma once

#include <pugixml.hpp>
#include <string>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void applyParagraphNumbering(pugi::xml_node paragraph_node,
                             CoreLogic::InputParagraph& paragraph,
                             const NumberingDefinition& definition,
                             ListNumberingCounters& counters);

} // namespace internal
} // namespace DocumentReaders