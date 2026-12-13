#include "core/d2p/LayoutEngine.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/LayoutMeasurer.h"
#include <exception>
#include <string>

namespace CoreLogic {

    NormalizedDocument LayoutEngine::normalize_document_input(
        const DocumentDataInput& input_document_data
    ) const {
        return document_normalizer.normalize_document(input_document_data);
    }

    MeasuredDocument LayoutEngine::measure_normalized_document(
        const NormalizedDocument& normalized_document,
        MissingFontPolicy missing_font_policy
    ) const {
        LayoutMeasurer layout_measurer(font_metrics_provider, missing_font_policy);
        return layout_measurer.measure_document(normalized_document);
    }

    PaginatedDocument LayoutEngine::paginate_measured_document(
        const MeasuredDocument& measured_document
    ) const {
        return document_layout_paginator.paginate_measured_document(measured_document);
    }

    DocumentDataOutput LayoutEngine::emit_paginated_document(
        const PaginatedDocument& paginated_document,
        MissingFontPolicy missing_font_policy
    ) const {
        LayoutMeasurer layout_measurer(font_metrics_provider, missing_font_policy);
        LayoutEmitter layout_emitter(layout_measurer);
        return layout_emitter.emit_paginated_document(paginated_document);
    }

    DocumentDataOutput LayoutEngine::calculate_document_layout(
        const DocumentDataInput& input_document_data,
        MissingFontPolicy missing_font_policy
    ) {
        try {
            // Pha 1: Chuẩn hóa và kiểm định toàn bộ dữ liệu đầu vào
            const NormalizedDocument normalized_document = normalize_document_input(input_document_data);

            bool has_any_valid_section = false;
            for (const NormalizedSection& section : normalized_document.sections) {
                if (section.is_section_valid == true) {
                    has_any_valid_section = true;
                    break;
                }
            }

            if (normalized_document.has_critical_errors == true || has_any_valid_section == false) {
                LayoutLogger::get_global_logger_instance().log_critical(
                    "LayoutEngine",
                    "Aborting pagination because phase 1 input normalization reported a critical error."
                );
                DocumentDataOutput aborted_output;
                aborted_output.diagnostic_records = normalized_document.diagnostic_records;
                return aborted_output;
            }

            // Pha 2: Đo đạc kích thước thực tế và dàn hộp tương đối
            LayoutMeasurer layout_measurer(font_metrics_provider, missing_font_policy);
            const MeasuredDocument measured_document = layout_measurer.measure_document(normalized_document);

            if (measured_document.has_critical_errors == true) {
                DocumentDataOutput aborted_output;
                aborted_output.diagnostic_records = measured_document.diagnostic_records;
                return aborted_output;
            }

            // Pha 3: Phân trang và cắt mảnh đồng bộ
            const PaginatedDocument paginated_document =
                document_layout_paginator.paginate_measured_document(measured_document);

            // Pha 4: Lắp Header/Footer, điền trường động và quy đổi tọa độ tuyệt đối PDF
            LayoutEmitter layout_emitter(layout_measurer);
            return layout_emitter.emit_paginated_document(paginated_document);
        } catch (const std::exception& exception_instance) {
            LayoutLogger::get_global_logger_instance().log_critical(
                "LayoutEngine",
                std::string("Unexpected exception in the four-phase layout pipeline: ") + exception_instance.what()
            );
            DocumentDataOutput failed_output;
            LayoutDiagnosticRecord error_record;
            error_record.severity_level = DiagnosticSeverityLevel::Critical;
            error_record.component_name = "LayoutEngine";
            error_record.error_message =
                std::string("Unexpected exception in the four-phase layout pipeline: ") + exception_instance.what();
            failed_output.diagnostic_records.push_back(error_record);
            return failed_output;
        } catch (...) {
            LayoutLogger::get_global_logger_instance().log_critical(
                "LayoutEngine",
                "Unknown exception in the four-phase layout pipeline."
            );
            DocumentDataOutput failed_output;
            LayoutDiagnosticRecord error_record;
            error_record.severity_level = DiagnosticSeverityLevel::Critical;
            error_record.component_name = "LayoutEngine";
            error_record.error_message = "Unknown exception in the four-phase layout pipeline.";
            failed_output.diagnostic_records.push_back(error_record);
            return failed_output;
        }
    }

} // namespace CoreLogic