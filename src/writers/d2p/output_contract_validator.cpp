#include "writers/d2p/OutputContractValidator.h"

#include "writers/d2p/WriterDiagnostics.h"

#include <cmath>
#include <filesystem>

namespace DocumentWriters {
namespace {

bool is_valid_utf8(const std::string& text) {
    for (std::size_t index = 0; index < text.size();) {
        const unsigned char first = static_cast<unsigned char>(text[index]);
        std::size_t length = 0;
        if (first <= 0x7F) {
            length = 1;
        } else if ((first & 0xE0) == 0xC0) {
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            length = 4;
        } else {
            return false;
        }

        if (index + length > text.size()) {
            return false;
        }
        for (std::size_t continuation = 1; continuation < length; ++continuation) {
            if ((static_cast<unsigned char>(text[index + continuation]) & 0xC0) != 0x80) {
                return false;
            }
        }
        index += length;
    }
    return true;
}

bool finite_positive(float value) {
    return std::isfinite(value) && value > 0.0f;
}

bool finite(float value) {
    return std::isfinite(value);
}

bool fail(const WriterDiagnostics& diagnostics,
          const WriterDiagnosticContext& context,
          const std::string& reason) {
    diagnostics.report(WriterDiagnosticLevel::Error, reason, &context);
    return false;
}

} // namespace

bool OutputContractValidator::validate(const CoreLogic::DocumentDataOutput& document,
                                       const std::string& output_file_path,
                                       const WriterDiagnostics& diagnostics) const {
    if (output_file_path.empty()) {
        diagnostics.report(WriterDiagnosticLevel::Error, "Output path is empty.");
        return false;
    }

    for (std::size_t page_index = 0; page_index < document.output_pages.size(); ++page_index) {
        const CoreLogic::OutputPage& page = document.output_pages[page_index];
        const WriterDiagnosticContext page_context { page_index + 1, 0, "page" };
        if (!finite_positive(page.page_width_in_points) || !finite_positive(page.page_height_in_points)) {
            return fail(diagnostics, page_context, "Page width and height must be finite positive values.");
        }
        if (page.text_blocks.empty() && page.image_blocks.empty() && page.line_blocks.empty()) {
            diagnostics.report(WriterDiagnosticLevel::Warning,
                               "An explicit blank page is valid and will be written.",
                               &page_context);
        }

        for (std::size_t index = 0; index < page.text_blocks.size(); ++index) {
            const auto& block = page.text_blocks[index];
            const WriterDiagnosticContext context { page_index + 1, index + 1, "text" };
            if (block.text_content.empty()) {
                diagnostics.report(WriterDiagnosticLevel::Info,
                                   "Empty text content is valid and may represent vertical spacing.",
                                   &context);
                continue;
            }
            if (!is_valid_utf8(block.text_content)) {
                return fail(diagnostics, context, "Text content is not valid UTF-8.");
            }
            if (!finite_positive(block.font_size) || !finite(block.coordinate_x) || !finite(block.coordinate_y)) {
                return fail(diagnostics, context, "Text font size and coordinates must be finite; font size must be positive.");
            }
        }

        for (std::size_t index = 0; index < page.image_blocks.size(); ++index) {
            const auto& block = page.image_blocks[index];
            const WriterDiagnosticContext context { page_index + 1, index + 1, "image" };
            if (!finite(block.coordinate_x) || !finite(block.coordinate_y) ||
                !finite_positive(block.width_in_points) || !finite_positive(block.height_in_points)) {
                return fail(diagnostics, context, "Image rectangle must contain finite coordinates and positive dimensions.");
            }
            const std::filesystem::path image_path(block.image_file_path);
            if (block.image_file_path.empty() || !std::filesystem::is_regular_file(image_path)) {
                diagnostics.report(WriterDiagnosticLevel::Warning,
                                   "Image file does not exist or is not a regular file; the image will be skipped.",
                                   &context);
            }
        }

        for (std::size_t index = 0; index < page.line_blocks.size(); ++index) {
            const auto& block = page.line_blocks[index];
            const WriterDiagnosticContext context { page_index + 1, index + 1, "line" };
            if (!finite(block.start_coordinate_x) || !finite(block.start_coordinate_y) ||
                !finite(block.end_coordinate_x) || !finite(block.end_coordinate_y) ||
                !finite_positive(block.line_thickness)) {
                return fail(diagnostics, context, "Line coordinates must be finite and thickness must be positive.");
            }
        }
    }

    return true;
}

} // namespace DocumentWriters
