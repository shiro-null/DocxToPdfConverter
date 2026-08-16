#pragma once

#include <pugixml.hpp>
#include <string>
#include <map>
#include <filesystem>
#include "docx_internal.h"

namespace DocumentReaders {
namespace internal {

void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                          const StylesDefinition& styles_definition,
                          const CoreLogic::InputTextRun& style_base_run,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& word_directory);

} // namespace internal
} // namespace DocumentReaders