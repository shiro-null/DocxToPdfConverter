#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/NormalizedDocument.h"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace CoreLogic {

    struct SectionInputSlice {
        std::size_t section_index = 0;
        PageSetup section_page_setup;
        std::vector<const DocumentBlock*> raw_body_blocks;
        std::vector<HeaderFooterReference> header_part_references;
        std::vector<HeaderFooterReference> footer_part_references;
        bool has_explicit_section_break = false;
    };

    class NormalizationContext {
    private:
        NormalizedDocument& target_normalized_document;

    public:
        std::vector<SectionInputSlice> section_input_slices;
        bool has_any_section_break = false;

        explicit NormalizationContext(NormalizedDocument& target_document)
            : target_normalized_document(target_document) {
        }

        void record_diagnostic(
            DiagnosticSeverityLevel severity_level,
            const std::string& component_name,
            const std::string& message,
            std::size_t page_index = 0,
            float coordinate_x = 0.0f,
            float coordinate_y = 0.0f
        ) {
            LayoutDiagnosticRecord diagnostic_record;
            diagnostic_record.severity_level = severity_level;
            diagnostic_record.component_name = component_name;
            diagnostic_record.error_message = message;
            diagnostic_record.page_index = page_index;
            diagnostic_record.coordinate_x = coordinate_x;
            diagnostic_record.coordinate_y = coordinate_y;

            target_normalized_document.diagnostic_records.push_back(diagnostic_record);

            if (severity_level == DiagnosticSeverityLevel::Critical) {
                target_normalized_document.has_critical_errors = true;
            }

            LayoutLogger& logger_instance = LayoutLogger::get_global_logger_instance();
            switch (severity_level) {
                case DiagnosticSeverityLevel::Information:
                    logger_instance.log_info(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Warning:
                    logger_instance.log_warning(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Error:
                    logger_instance.log_error(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Critical:
                    logger_instance.log_critical(component_name, message);
                    break;
            }
        }
    };

    class INormalizationPass {
    public:
        virtual ~INormalizationPass() = default;

        virtual std::string get_pass_name() const = 0;
        virtual void execute_pass(
            const DocumentDataInput& raw_input_document,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) = 0;
    };

    void register_standard_normalization_passes(
        std::vector<std::unique_ptr<INormalizationPass>>& target_passes
    );

} // namespace CoreLogic
