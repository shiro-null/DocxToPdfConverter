#pragma once

#include <pugixml.hpp>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void parseSectionBreakReferences(pugi::xml_node sect_pr_node, CoreLogic::InputSectionBreak& section_break);
void parsePageSetup(pugi::xml_node sect_pr_node, CoreLogic::PageSetup& page_setup);
void appendBlocksFromContentNode(pugi::xml_node content_node,
                                 std::vector<CoreLogic::DocumentBlock>& blocks,
                                 const NumberingDefinition& numbering_definition,
                                 ListNumberingCounters& list_counters,
                                 const StylesDefinition& styles_definition,
                                 const std::map<std::string, std::string>& image_relationships,
                                 const std::filesystem::path& package_root_directory,
                                 const std::filesystem::path& word_directory);
void parseHeaderFooterPart(const std::filesystem::path& package_root_directory,
                           const std::filesystem::path& word_directory,
                           const std::string& relationship_target,
                           const NumberingDefinition& numbering_definition,
                           ListNumberingCounters& list_counters,
                           const StylesDefinition& styles_definition,
                           const std::map<std::string, std::string>& image_relationships,
                           CoreLogic::HeaderFooterPart& header_footer_part);

} // namespace internal
} // namespace DocumentReaders