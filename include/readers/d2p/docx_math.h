#pragma once

#include <optional>
#include <pugixml.hpp>
#include <string>
#include "core/d2p/DocumentData.h"
#include "readers/d2p/docx_internal.h"

namespace DocumentReaders {
namespace internal {

    void appendOmmlMathParagraphRuns(
        pugi::xml_node math_paragraph_xml_node,
        ParagraphExtraction& target_extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const DocxPackageContext& package_context,
        std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment,
        CoreLogic::DynamicFieldType inherited_field_type,
        const std::string& inherited_field_instruction
    );

    void appendOmmlInlineMathRun(
        pugi::xml_node inline_math_xml_node,
        ParagraphExtraction& target_extraction,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const DocxPackageContext& package_context,
        CoreLogic::DynamicFieldType inherited_field_type,
        const std::string& inherited_field_instruction
    );

    void finalizeOmmlParagraphRuns(
        ParagraphExtraction& target_extraction,
        const DocxPackageContext& package_context,
        std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment
    );

} // namespace internal
} // namespace DocumentReaders