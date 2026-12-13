#pragma once

#include <pugixml.hpp>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void parseSectionBreakReferences(pugi::xml_node section_properties_node, CoreLogic::InputSectionBreak& section_break);
void parsePageSetup(pugi::xml_node section_properties_node, CoreLogic::PageSetup& page_setup);

void parseNodeIntoBlocks(pugi::xml_node node,
                         std::vector<CoreLogic::DocumentBlock>& output_blocks,
                         const NumberingDefinition& numbering_definition,
                         ListNumberingCounters& list_counters,
                         const StylesDefinition& styles_definition,
                         const std::map<std::string, std::string>& image_relationships,
                         const DocxPackageContext& ctx,
                         CoreLogic::PageSetup& current_page_setup,
                         const std::string& region = "body",
                         const std::vector<StyleDefinition>* table_style_inheritance_chain = nullptr);

void appendBlocksFromContentNode(pugi::xml_node content_node,
                                 std::vector<CoreLogic::DocumentBlock>& blocks,
                                 const NumberingDefinition& numbering_definition,
                                 ListNumberingCounters& list_counters,
                                 const StylesDefinition& styles_definition,
                                 const std::map<std::string, std::string>& image_relationships,
                                 const DocxPackageContext& ctx,
                                 CoreLogic::PageSetup& current_page_setup,
                                 const std::string& region);

void parseHeaderFooterPart(const DocxPackageContext& ctx,
                           const std::string& relationship_target,
                           const NumberingDefinition& numbering_definition,
                           ListNumberingCounters& list_counters,
                           const StylesDefinition& styles_definition,
                           const std::map<std::string, std::string>& image_relationships,
                           CoreLogic::HeaderFooterPart& header_footer_part,
                           CoreLogic::PageSetup& current_page_setup);

} // namespace internal
} // namespace DocumentReaders