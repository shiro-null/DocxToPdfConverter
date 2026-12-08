#include "writers/d2p/WriterFacade.h"

#include "writers/d2p/ContentStreamComposer.h"
#include "writers/d2p/CoreCoordinateAdapter.h"
#include "writers/d2p/FontResourceResolver.h"
#include "writers/d2p/OutputContractValidator.h"
#include "writers/d2p/OutputFileSink.h"
#include "writers/d2p/PageRenderPlanner.h"
#include "writers/d2p/PdfObjectGraphBuilder.h"
#include "writers/d2p/PdfSerializer.h"
#include "writers/d2p/WriterDiagnostics.h"

#include <filesystem>
#include <vector>

namespace DocumentWriters {

WriterFacade::WriterFacade(WriterDiagnostics& diagnostics)
    : diagnostics(diagnostics) {
}

bool WriterFacade::write(const CoreLogic::DocumentDataOutput& document_data_output,
                         const std::string& output_file_path) {
    return write(document_data_output, std::filesystem::path(output_file_path));
}

bool WriterFacade::write(const CoreLogic::DocumentDataOutput& document_data_output,
                         const std::filesystem::path& output_file_path) {
    const std::string diagnostic_output_path = output_file_path.u8string();
    try {
        OutputContractValidator validator;
        if (!validator.validate(document_data_output, diagnostic_output_path, diagnostics)) {
            return false;
        }

        CoreCoordinateAdapter coordinate_adapter;
        PageRenderPlanner planner(coordinate_adapter);
        std::vector<PageRenderPlan> page_plans;
        if (document_data_output.output_pages.empty()) {
            page_plans.push_back(PageRenderPlan { 595.28f, 841.89f, {} });
            diagnostics.report(WriterDiagnosticLevel::Warning,
                               "Document has no output pages; a blank A4 page will be written.");
        } else {
            page_plans.reserve(document_data_output.output_pages.size());
            for (const auto& page : document_data_output.output_pages) {
                page_plans.push_back(planner.create_plan(page));
            }
        }

        PdfObjectGraphBuilder object_graph;
        FontResourceResolver fonts(object_graph.document(), diagnostics);
        ContentStreamComposer composer;
        for (std::size_t page_index = 0; page_index < page_plans.size(); ++page_index) {
            const PageRenderPlan& plan = page_plans[page_index];
            auto& page = object_graph.create_page(plan.width, plan.height);
            composer.compose(plan, page, fonts, object_graph, diagnostics, page_index);
        }

        PdfSerializer serializer;
        OutputFileSink output_sink;
        const OutputWriteResult write_result = output_sink.write_atomically(
            output_file_path,
            [&](const std::filesystem::path& temporary_path) {
                serializer.serialize(object_graph.document(), temporary_path);
            });
        if (!write_result.success) {
            diagnostics.report(WriterDiagnosticLevel::Error,
                               "Unable to write the output PDF. " + write_result.error_message);
            return false;
        }

        diagnostics.report(WriterDiagnosticLevel::Info,
                           "PDF written successfully: " + diagnostic_output_path);
        return true;
    } catch (const std::exception& error) {
        diagnostics.report(WriterDiagnosticLevel::Error,
                           "PDF generation failed: " + std::string(error.what()));
        return false;
    }
}

} // namespace DocumentWriters
