#pragma once

#include <pugixml.hpp>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void parseCellContent(pugi::xml_node cell_node,
                      std::vector<CoreLogic::DocumentBlock>& cell_contents,
                      const NumberingDefinition& numbering_definition,
                      ListNumberingCounters& list_counters,
                      const StylesDefinition& styles_definition,
                      const std::map<std::string, std::string>& image_relationships,
                      const std::filesystem::path& package_root_directory,
                      const std::filesystem::path& content_directory);

CoreLogic::InputTable parseTable(pugi::xml_node table_node,
                                 const NumberingDefinition& numbering_definition,
                                 ListNumberingCounters& list_counters,
                                 const StylesDefinition& styles_definition,
                                 const std::map<std::string, std::string>& image_relationships,
                                 const std::filesystem::path& package_root_directory,
                                 const std::filesystem::path& content_directory);

} // namespace internal
} // namespace DocumentReaders