#include "core/d2p/DocumentData.h"
#include "writers/d2p/CoreCoordinateAdapter.h"
#include "writers/d2p/OutputContractValidator.h"
#include "writers/d2p/PageRenderPlanner.h"
#include "writers/d2p/PdfWriter.h"
#include "writers/d2p/WriterDiagnostics.h"

#include <podofo/podofo.h>

#include <filesystem>
#include <fstream>
#include <cmath>
#include <iterator>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

CoreLogic::OutputTextBlock make_text(const std::string& text, float x = 72.0f, float y = 769.0f) {
    CoreLogic::OutputTextBlock block {};
    block.text_content = text;
    block.font_family = "Noto Sans";
    block.font_size = 12.0f;
    block.coordinate_x = x;
    block.coordinate_y = y;
    return block;
}

CoreLogic::DocumentDataOutput make_document() {
    CoreLogic::OutputPage page;
    page.text_blocks.push_back(make_text("Tiếng Việt: Đặng Thái Sơn — ă â ê ô ơ ư đ"));
    page.text_blocks.push_back(make_text("Bold italic underline", 72.0f, 745.0f));
    page.text_blocks.back().is_bold = true;
    page.text_blocks.back().is_italic = true;
    page.text_blocks.back().is_underline = true;
    page.image_blocks.push_back({ "fixtures/sample.png", 72.0f, 580.0f, 96.0f, 72.0f });
    page.image_blocks.push_back({ "fixtures/sample.jpg", 190.0f, 580.0f, 144.0f, 96.0f });
    page.line_blocks.push_back({ 72.0f, 740.0f, 360.0f, 740.0f, 1.0f });
    page.line_blocks.push_back({ 72.0f, 540.0f, 360.0f, 540.0f, 1.0f });
    page.line_blocks.push_back({ 72.0f, 540.0f, 72.0f, 740.0f, 1.0f });
    page.line_blocks.push_back({ 360.0f, 540.0f, 360.0f, 740.0f, 1.0f });

    CoreLogic::DocumentDataOutput document;
    document.output_pages.push_back(page);
    return document;
}

void test_validator() {
    std::ostringstream log;
    DocumentWriters::WriterDiagnostics diagnostics(log);
    DocumentWriters::OutputContractValidator validator;
    const std::filesystem::path output = std::filesystem::temp_directory_path() / "writer-validator.pdf";

    CoreLogic::DocumentDataOutput invalid = make_document();
    invalid.output_pages.front().text_blocks.front().font_size = std::numeric_limits<float>::quiet_NaN();
    require(!validator.validate(invalid, output.string(), diagnostics), "NaN font size must fail validation.");

    CoreLogic::DocumentDataOutput blank;
    require(validator.validate(blank, output.string(), diagnostics), "A blank document is a supported compatibility case.");

    CoreLogic::DocumentDataOutput blank_page = make_document();
    blank_page.output_pages.front().text_blocks.clear();
    blank_page.output_pages.front().image_blocks.clear();
    blank_page.output_pages.front().line_blocks.clear();
    require(validator.validate(blank_page, output.string(), diagnostics), "An explicit blank page must be valid.");

    CoreLogic::DocumentDataOutput missing_image = make_document();
    missing_image.output_pages.front().image_blocks.front().image_file_path = "fixtures/does-not-exist.png";
    require(validator.validate(missing_image, output.string(), diagnostics), "A missing image must be a soft validation warning.");
}

void test_adapter_and_planner() {
    DocumentWriters::CoreCoordinateAdapter adapter;
    const auto point = adapter.to_pdf_point(72.0f, 769.0f);
    require(point.x == 72.0f && point.y == 769.0f, "Core coordinates must map directly to PDF coordinates.");

    CoreLogic::OutputPage page;
    page.line_blocks.push_back({ 1.0f, 2.0f, 3.0f, 4.0f, 1.0f });
    page.image_blocks.push_back({ "planner-only.png", 5.0f, 6.0f, 7.0f, 8.0f });
    page.text_blocks.push_back(make_text("text", 9.0f, 10.0f));
    DocumentWriters::PageRenderPlanner planner(adapter);
    const auto plan = planner.create_plan(page);

    require(plan.commands.size() == 3, "Planner must preserve every block.");
    require(std::holds_alternative<DocumentWriters::RenderLineCommand>(plan.commands[0]), "Lines must render first.");
    require(std::holds_alternative<DocumentWriters::RenderImageCommand>(plan.commands[1]), "Images must render second.");
    require(std::holds_alternative<DocumentWriters::RenderTextCommand>(plan.commands[2]), "Text must render last.");
}

void test_pdf_output() {
    const std::filesystem::path output = std::filesystem::temp_directory_path() / "writer-integration.pdf";
    std::error_code error;
    std::filesystem::remove(output, error);

    DocumentWriters::PdfWriter writer;
    require(writer.write(make_document(), output.string()), "Writer must create a valid PDF.");
    require(std::filesystem::is_regular_file(output), "Output PDF must exist.");

    std::ifstream output_stream(output, std::ios::binary);
    const std::string pdf_bytes((std::istreambuf_iterator<char>(output_stream)), std::istreambuf_iterator<char>());
    output_stream.close();
    const auto count_images = [&pdf_bytes]() {
        constexpr const char image_marker[] = "/Subtype/Image";
        std::size_t count = 0;
        std::size_t position = 0;
        while ((position = pdf_bytes.find(image_marker, position)) != std::string::npos) {
            ++count;
            position += sizeof(image_marker) - 1;
        }
        return count;
    };
    require(count_images() == 2, "PDF must embed one PNG and one JPEG image XObject.");
    require(pdf_bytes.find("/DCTDecode") != std::string::npos, "JPEG must be embedded with its native PDF filter.");

    CoreLogic::DocumentDataOutput missing_image = make_document();
    missing_image.output_pages.front().image_blocks.front().image_file_path = "fixtures/does-not-exist.png";
    require(writer.write(missing_image, output.string()), "A missing image must not invalidate the complete PDF.");
    require(std::filesystem::is_regular_file(output), "The PDF must remain available after an image is skipped.");

    CoreLogic::DocumentDataOutput blank_page;
    CoreLogic::OutputPage page;
    page.page_width_in_points = 595.28f;
    page.page_height_in_points = 841.89f;
    blank_page.output_pages.push_back(page);
    require(writer.write(blank_page, output.string()), "A blank page must still produce a PDF.");

    CoreLogic::DocumentDataOutput invalid = make_document();
    invalid.output_pages.front().text_blocks.front().text_content.clear();
    require(writer.write(invalid, output.string()), "An empty text block must be retained as supported spacing.");
    require(std::filesystem::file_size(output) > 0, "Valid output with empty text must produce a non-empty PDF.");

    std::filesystem::remove(output, error);
}

void test_large_document() {
    CoreLogic::DocumentDataOutput document;
    for (int page_index = 0; page_index < 100; ++page_index) {
        CoreLogic::OutputPage page;
        page.text_blocks.push_back(make_text("Trang kiểm thử lớn " + std::to_string(page_index + 1)));
        page.line_blocks.push_back({ 72.0f, 730.0f, 360.0f, 730.0f, 0.5f });
        document.output_pages.push_back(page);
    }

    const std::filesystem::path output = std::filesystem::temp_directory_path() / "writer-large-document.pdf";
    std::error_code error;
    std::filesystem::remove(output, error);
    DocumentWriters::PdfWriter writer;
    require(writer.write(document, output.string()), "Writer must support a 100-page document.");

    PoDoFo::PdfMemDocument opened_pdf;
    opened_pdf.Load(output.string());
    require(opened_pdf.GetPages().GetCount() == 100, "Large document must keep every page.");
    const PoDoFo::Rect media_box = opened_pdf.GetPages().GetPageAt(0).GetMediaBox();
    require(std::fabs(media_box.Width - 595.28) < 0.01 && std::fabs(media_box.Height - 841.89) < 0.01,
            "PDF media box must match core page geometry.");
    std::filesystem::remove(output, error);
}

} // namespace

int main() {
    try {
        test_validator();
        test_adapter_and_planner();
        test_pdf_output();
        test_large_document();
        std::cout << "Writer tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Writer test failure: " << error.what() << '\n';
        return 1;
    }
}
