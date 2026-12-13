#include "core/d2p/DocumentData.h"
#include "writers/d2p/CoreCoordinateAdapter.h"
#include "writers/d2p/OutputContractValidator.h"
#include "writers/d2p/PageRenderPlanner.h"
#include "writers/d2p/PdfWriter.h"
#include "writers/d2p/WriterDiagnostics.h"

#include <podofo/podofo.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

CoreLogic::OutputPage create_standard_a4_output_page() {
    CoreLogic::OutputPage page;
    page.page_width_in_points = 595.28f;
    page.page_height_in_points = 841.89f;
    return page;
}

CoreLogic::OutputTextBlock make_text_block(
    const std::string& text_content,
    float coordinate_x = 72.0f,
    float coordinate_y = 769.0f
) {
    CoreLogic::OutputTextBlock text_block;
    text_block.text_content = text_content;
    text_block.font_family = "Noto Sans";
    text_block.font_size = 12.0f;
    text_block.coordinate_x = coordinate_x;
    text_block.coordinate_y = coordinate_y;
    text_block.is_layout_valid = true;
    return text_block;
}

CoreLogic::OutputImage make_image_block(
    const std::string& image_file_path,
    float coordinate_x,
    float coordinate_y,
    float width_in_points,
    float height_in_points,
    float rotation_degrees = 0.0f
) {
    CoreLogic::OutputImage image_block;
    image_block.image_file_path = image_file_path;
    image_block.coordinate_x = coordinate_x;
    image_block.coordinate_y = coordinate_y;
    image_block.width_in_points = width_in_points;
    image_block.height_in_points = height_in_points;
    image_block.rotation_degrees = rotation_degrees;
    image_block.is_layout_valid = true;
    return image_block;
}

CoreLogic::OutputLine make_line_block(
    float start_x,
    float start_y,
    float end_x,
    float end_y,
    float line_thickness
) {
    CoreLogic::OutputLine line_block;
    line_block.start_coordinate_x = start_x;
    line_block.start_coordinate_y = start_y;
    line_block.end_coordinate_x = end_x;
    line_block.end_coordinate_y = end_y;
    line_block.line_thickness = line_thickness;
    return line_block;
}

CoreLogic::OutputRectangle make_rectangle_block(
    float coordinate_x,
    float coordinate_y,
    float width_in_points,
    float height_in_points,
    const std::string& fill_color
) {
    CoreLogic::OutputRectangle rectangle_block;
    rectangle_block.coordinate_x = coordinate_x;
    rectangle_block.coordinate_y = coordinate_y;
    rectangle_block.width_in_points = width_in_points;
    rectangle_block.height_in_points = height_in_points;
    rectangle_block.fill_color = fill_color;
    return rectangle_block;
}

CoreLogic::DocumentDataOutput make_sample_document() {
    CoreLogic::OutputPage page = create_standard_a4_output_page();

    page.rectangle_blocks.push_back(make_rectangle_block(70.0f, 764.0f, 260.0f, 18.0f, "#FEF08A"));

    CoreLogic::OutputTextBlock vietnamese_text = make_text_block("Tiếng Việt: Đặng Thái Sơn — ă â ê ô ơ ư đ");
    vietnamese_text.text_color = "#1E3A8A";
    page.text_blocks.push_back(vietnamese_text);

    CoreLogic::OutputTextBlock styled_text = make_text_block("Bold italic underline strike", 72.0f, 745.0f);
    styled_text.is_bold = true;
    styled_text.is_italic = true;
    styled_text.is_underline = true;
    styled_text.is_strikethrough = true;
    styled_text.text_color = "#B91C1C";
    styled_text.character_spacing_in_points = 0.5f;
    page.text_blocks.push_back(styled_text);

    // Khối chữ và ảnh được Core đánh dấu is_layout_valid = false phải được bỏ qua an toàn
    CoreLogic::OutputTextBlock reserved_blank_text;
    reserved_blank_text.text_content = "MissingFontPlaceholder";
    reserved_blank_text.font_size = 0.0f;
    reserved_blank_text.coordinate_x = 72.0f;
    reserved_blank_text.coordinate_y = 720.0f;
    reserved_blank_text.is_layout_valid = false;
    reserved_blank_text.diagnostic_error_message = "Missing font reserved blank space";
    page.text_blocks.push_back(reserved_blank_text);

    CoreLogic::OutputImage broken_image;
    broken_image.image_file_path = "fixtures/nonexistent_missing.png";
    broken_image.width_in_points = 0.0f;
    broken_image.height_in_points = 0.0f;
    broken_image.is_layout_valid = false;
    broken_image.diagnostic_error_message = "Missing image file";
    page.image_blocks.push_back(broken_image);

    page.image_blocks.push_back(make_image_block("fixtures/sample.png", 72.0f, 580.0f, 96.0f, 72.0f));
    page.image_blocks.push_back(make_image_block("fixtures/sample.jpg", 190.0f, 580.0f, 144.0f, 96.0f, 15.0f));

    page.line_blocks.push_back(make_line_block(72.0f, 740.0f, 360.0f, 740.0f, 1.0f));
    page.line_blocks.push_back(make_line_block(72.0f, 540.0f, 360.0f, 540.0f, 1.0f));
    page.line_blocks.push_back(make_line_block(72.0f, 540.0f, 72.0f, 740.0f, 1.0f));
    page.line_blocks.push_back(make_line_block(360.0f, 540.0f, 360.0f, 740.0f, 1.0f));

    CoreLogic::DocumentDataOutput document;
    document.output_pages.push_back(page);
    return document;
}

void test_validator() {
    std::ostringstream log_stream;
    DocumentWriters::WriterDiagnostics diagnostics(log_stream);
    DocumentWriters::OutputContractValidator validator;
    const std::filesystem::path output_path = std::filesystem::temp_directory_path() / "writer-validator.pdf";

    CoreLogic::DocumentDataOutput valid_document = make_sample_document();
    require(
        validator.validate(valid_document, output_path.string(), diagnostics),
        "Valid document with Fail-Visible invalid blocks must pass validation."
    );

    CoreLogic::DocumentDataOutput invalid_font_document = make_sample_document();
    invalid_font_document.output_pages.front().text_blocks.front().font_size =
        std::numeric_limits<float>::quiet_NaN();
    require(
        !validator.validate(invalid_font_document, output_path.string(), diagnostics),
        "NaN font size on a valid text block must fail validation."
    );

    CoreLogic::DocumentDataOutput invalid_rectangle_document = make_sample_document();
    invalid_rectangle_document.output_pages.front().rectangle_blocks.front().width_in_points = -5.0f;
    require(
        !validator.validate(invalid_rectangle_document, output_path.string(), diagnostics),
        "Negative rectangle width must fail validation."
    );

    CoreLogic::DocumentDataOutput blank_document;
    require(
        validator.validate(blank_document, output_path.string(), diagnostics),
        "A blank document is a supported compatibility case."
    );
}

void test_adapter_and_planner() {
    DocumentWriters::CoreCoordinateAdapter coordinate_adapter;
    const DocumentWriters::RenderPoint mapped_point = coordinate_adapter.to_pdf_point(72.0f, 769.0f);
    require(
        mapped_point.x == 72.0f && mapped_point.y == 769.0f,
        "Core coordinates must map directly to PDF coordinates."
    );

    CoreLogic::OutputPage page = create_standard_a4_output_page();
    page.rectangle_blocks.push_back(make_rectangle_block(10.0f, 20.0f, 100.0f, 15.0f, "#EFF6FF"));
    page.line_blocks.push_back(make_line_block(1.0f, 2.0f, 3.0f, 4.0f, 1.0f));
    page.image_blocks.push_back(make_image_block("planner-only.png", 5.0f, 6.0f, 7.0f, 8.0f));

    CoreLogic::OutputImage skipped_invalid_image = make_image_block("skipped.png", 1.0f, 1.0f, 10.0f, 10.0f);
    skipped_invalid_image.is_layout_valid = false;
    page.image_blocks.push_back(skipped_invalid_image);

    page.text_blocks.push_back(make_text_block("text", 9.0f, 10.0f));
    CoreLogic::OutputTextBlock skipped_invalid_text = make_text_block("skipped", 20.0f, 10.0f);
    skipped_invalid_text.is_layout_valid = false;
    page.text_blocks.push_back(skipped_invalid_text);

    DocumentWriters::PageRenderPlanner planner(coordinate_adapter);
    const DocumentWriters::PageRenderPlan render_plan = planner.create_plan(page);

    require(render_plan.commands.size() == 4, "Planner must emit only valid commands in 4 layers.");
    require(
        std::holds_alternative<DocumentWriters::RenderRectangleCommand>(render_plan.commands[0]),
        "Rectangles must render first."
    );
    require(
        std::holds_alternative<DocumentWriters::RenderImageCommand>(render_plan.commands[1]),
        "Images must render second."
    );
    require(
        std::holds_alternative<DocumentWriters::RenderLineCommand>(render_plan.commands[2]),
        "Lines must render third."
    );
    require(
        std::holds_alternative<DocumentWriters::RenderTextCommand>(render_plan.commands[3]),
        "Text must render last."
    );
}

void test_pdf_output() {
    const std::filesystem::path output_path = std::filesystem::temp_directory_path() / "writer-integration.pdf";
    std::error_code remove_error;
    std::filesystem::remove(output_path, remove_error);

    DocumentWriters::PdfWriter pdf_writer;
    std::cout << "[WriterTests] test_pdf_output: writing sample PDF...\n" << std::flush;
    require(pdf_writer.write(make_sample_document(), output_path), "Writer must create a valid PDF.");
    std::cout << "[WriterTests] test_pdf_output: sample PDF written.\n" << std::flush;
    require(std::filesystem::is_regular_file(output_path), "Output PDF must exist.");

    std::ifstream output_stream(output_path, std::ios::binary);
    const std::string pdf_bytes(
        (std::istreambuf_iterator<char>(output_stream)),
        std::istreambuf_iterator<char>()
    );
    const auto count_embedded_images = [&pdf_bytes]() {
        constexpr const char image_marker[] = "/Subtype/Image";
        std::size_t image_count = 0;
        std::size_t search_position = 0;
        while ((search_position = pdf_bytes.find(image_marker, search_position)) != std::string::npos) {
            ++image_count;
            search_position += sizeof(image_marker) - 1;
        }
        return image_count;
    };
    require(count_embedded_images() == 2, "PDF must embed one PNG and one JPEG image XObject.");
    require(
        pdf_bytes.find("/DCTDecode") != std::string::npos,
        "JPEG must be embedded with its native PDF filter."
    );

    CoreLogic::DocumentDataOutput invalid_document = make_sample_document();
    invalid_document.output_pages.front().text_blocks.front().font_size = -12.0f;
    const auto original_file_size = std::filesystem::file_size(output_path);
    require(
        !pdf_writer.write(invalid_document, output_path),
        "Invalid output must fail validation before writing."
    );
    require(
        std::filesystem::file_size(output_path) == original_file_size,
        "Validation failure must not replace an existing PDF."
    );

    std::filesystem::remove(output_path, remove_error);
}

void test_large_document() {
    CoreLogic::DocumentDataOutput large_document;
    for (int page_index = 0; page_index < 100; ++page_index) {
        CoreLogic::OutputPage page = create_standard_a4_output_page();
        page.text_blocks.push_back(make_text_block("Trang kiểm thử lớn " + std::to_string(page_index + 1)));
        page.line_blocks.push_back(make_line_block(72.0f, 730.0f, 360.0f, 730.0f, 0.5f));
        large_document.output_pages.push_back(std::move(page));
    }

    const std::filesystem::path output_path = std::filesystem::temp_directory_path() / "writer-large-document.pdf";
    std::error_code remove_error;
    std::filesystem::remove(output_path, remove_error);

    DocumentWriters::PdfWriter pdf_writer;
    std::cout << "[WriterTests] test_large_document: writing 100-page PDF...\n" << std::flush;
    require(pdf_writer.write(large_document, output_path), "Writer must support a 100-page document.");

    std::cout << "[WriterTests] test_large_document: calling opened_pdf.Load...\n" << std::flush;
    PoDoFo::PdfMemDocument opened_pdf;
    opened_pdf.Load(output_path.string());
    require(opened_pdf.GetPages().GetCount() == 100, "Large document must keep every page.");
    const PoDoFo::Rect media_box = opened_pdf.GetPages().GetPageAt(0).GetMediaBox();
    require(
        std::fabs(media_box.Width - 595.28) < 0.01 && std::fabs(media_box.Height - 841.89) < 0.01,
        "PDF media box must match core page geometry."
    );
    std::filesystem::remove(output_path, remove_error);
}

} // namespace

int main() {
    try {
        std::cout << "[WriterTests] Running test_validator...\n" << std::flush;
        test_validator();
        std::cout << "[WriterTests] Passed test_validator. Running test_adapter_and_planner...\n" << std::flush;
        test_adapter_and_planner();
        std::cout << "[WriterTests] Passed test_adapter_and_planner. Running test_pdf_output...\n" << std::flush;
        test_pdf_output();
        std::cout << "[WriterTests] Passed test_pdf_output. Running test_large_document...\n" << std::flush;
        test_large_document();
        std::cout << "Writer tests passed.\n" << std::flush;
        return 0;
    } catch (const std::exception& error_exception) {
        std::cerr << "Writer test failure: " << error_exception.what() << '\n';
        return 1;
    }
}