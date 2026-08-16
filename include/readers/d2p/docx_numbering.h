#pragma once

#include <pugixml.hpp>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void applyParagraphNumbering(pugi::xml_node p_node,
                             CoreLogic::InputParagraph& para,
                             const NumberingDefinition& definition,
                             ListNumberingCounters& counters);

} // namespace internal
} // namespace DocumentReaders