#include "core/d2p/FreeTypeHarfBuzzMetricsProvider.h"
#include "core/d2p/LayoutEmitter.h"
#include "core/d2p/LayoutEngine.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/LayoutMeasurer.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

    void assert_condition(bool condition, const std::string& failure_message) {
        if (condition == false) {
            throw std::runtime_error(failure_message);
        }
    }

    bool approximately_equal(float left_value, float right_value, float tolerance = 0.05f) {
        return std::abs(left_value - right_value) <= tolerance;
    }

    CoreLogic::PageSetup create_standard_page_setup() {
        CoreLogic::PageSetup page_setup;
        page_setup.page_width_in_points = 595.0f;
        page_setup.page_height_in_points = 842.0f;
        page_setup.margin_left_in_points = 72.0f;
        page_setup.margin_right_in_points = 72.0f;
        page_setup.margin_top_in_points = 72.0f;
        page_setup.margin_bottom_in_points = 72.0f;
        page_setup.header_distance_in_points = 36.0f;
        page_setup.footer_distance_in_points = 36.0f;
        return page_setup;
    }

    CoreLogic::PaginatedPage create_base_paginated_page(
        std::size_t global_page_number,
        std::size_t section_index = 0,
        std::size_t page_in_section = 1,
        std::size_t total_pages_in_section = 1
    ) {
        CoreLogic::PaginatedPage page;
        page.global_page_number = global_page_number;
        page.section_index = section_index;
        page.page_number_within_section = page_in_section;
        page.total_pages_within_section = total_pages_in_section;
        page.is_first_page_of_section = (page_in_section == 1);
        page.is_even_page = ((global_page_number % 2) == 0);
        page.page_setup = create_standard_page_setup();
        page.content_area_width_in_points =
            page.page_setup.page_width_in_points - page.page_setup.margin_left_in_points - page.page_setup.margin_right_in_points;
        page.content_area_height_in_points =
            page.page_setup.page_height_in_points - page.page_setup.margin_top_in_points - page.page_setup.margin_bottom_in_points;
        return page;
    }

    void test_top_down_to_pdf_coordinates_and_baseline_shifts() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        CoreLogic::PaginatedParagraphFragment paragraph_fragment;
        paragraph_fragment.container_width_in_points = 451.0f;
        paragraph_fragment.applied_space_before_in_points = 10.0f;
        paragraph_fragment.fragment_lines_height_in_points = 20.0f;

        CoreLogic::MeasuredLine line;
        line.line_height_in_points = 20.0f;
        line.baseline_offset_from_line_top_in_points = 15.0f;

        CoreLogic::MeasuredTextRunFragment normal_run;
        normal_run.rendered_text_content = "H";
        normal_run.resolved_font_family = "TestFont";
        normal_run.effective_font_size_in_points = 12.0f;
        normal_run.relative_coordinate_x = 0.0f;
        normal_run.baseline_offset_y_in_points = 0.0f;
        normal_run.measured_width_in_points = 10.0f;
        line.text_fragments.push_back(normal_run);

        CoreLogic::MeasuredTextRunFragment subscript_run = normal_run;
        subscript_run.rendered_text_content = "2";
        subscript_run.relative_coordinate_x = 10.0f;
        subscript_run.baseline_offset_y_in_points = -2.0f;
        line.text_fragments.push_back(subscript_run);

        CoreLogic::MeasuredTextRunFragment superscript_run = normal_run;
        superscript_run.rendered_text_content = "+";
        superscript_run.relative_coordinate_x = 20.0f;
        superscript_run.baseline_offset_y_in_points = 4.0f;
        line.text_fragments.push_back(superscript_run);

        paragraph_fragment.lines.push_back(line);

        CoreLogic::PlacedContentBlock placed;
        placed.offset_from_container_top_in_points = 0.0f;
        placed.occupied_height_in_points = 30.0f;
        placed.block_fragment = paragraph_fragment;
        page.placed_blocks.push_back(placed);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages.size() == 1, "Test 1: Phai xuat dung 1 trang.");
        assert_condition(output.output_pages[0].text_blocks.size() == 3, "Test 1: Phai xuat dung 3 text block.");

        // content_top_pdf_y = 842 - 72 = 770; lines_top = 770 - 10 = 760; baseline = 760 - 15 = 745
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[0].coordinate_x, 72.0f), "Test 1: X sai.");
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[0].coordinate_y, 745.0f), "Test 1: Baseline Y sai.");
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[1].coordinate_y, 743.0f), "Test 1: Subscript Y phai thap hon baseline.");
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[2].coordinate_y, 749.0f), "Test 1: Superscript Y phai cao hon baseline.");
    }

    void test_split_paragraph_shading_and_borders() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 2;

        CoreLogic::ParagraphBorders borders;
        borders.top = { true, 1.0f, "000000" };
        borders.bottom = { true, 1.0f, "000000" };
        borders.left = { true, 1.0f, "000000" };
        borders.right = { true, 1.0f, "000000" };

        // Trang 1: mảnh đầu (is_first = true, is_last = false) -> chỉ có viền trên, trái, phải (3 cạnh)
        CoreLogic::PaginatedPage page1 = create_base_paginated_page(1, 0, 1, 2);
        CoreLogic::PaginatedParagraphFragment first_fragment;
        first_fragment.container_width_in_points = 400.0f;
        first_fragment.fragment_lines_height_in_points = 40.0f;
        first_fragment.shading_fill = "EEEEEE";
        first_fragment.borders = borders;
        first_fragment.is_first_fragment = true;
        first_fragment.is_last_fragment = false;
        CoreLogic::PlacedContentBlock placed1;
        placed1.block_fragment = first_fragment;
        page1.placed_blocks.push_back(placed1);
        document.pages.push_back(page1);

        // Trang 2: mảnh cuối (is_first = false, is_last = true) -> chỉ có viền dưới, trái, phải (3 cạnh)
        CoreLogic::PaginatedPage page2 = create_base_paginated_page(2, 0, 2, 2);
        CoreLogic::PaginatedParagraphFragment last_fragment = first_fragment;
        last_fragment.fragment_lines_height_in_points = 20.0f;
        last_fragment.is_first_fragment = false;
        last_fragment.is_last_fragment = true;
        CoreLogic::PlacedContentBlock placed2;
        placed2.block_fragment = last_fragment;
        page2.placed_blocks.push_back(placed2);
        document.pages.push_back(page2);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages[0].rectangle_blocks.size() == 1, "Test 2: Trang 1 thieu nen shading.");
        assert_condition(approximately_equal(output.output_pages[0].rectangle_blocks[0].height_in_points, 40.0f),
            "Test 2: Chieu cao shading trang 1 sai.");
        assert_condition(output.output_pages[0].line_blocks.size() == 3,
            "Test 2: Manh dau chi duoc ve 3 canh vien (bo vien duoi).");
        assert_condition(output.output_pages[1].line_blocks.size() == 3,
            "Test 2: Manh cuoi chi duoc ve 3 canh vien (bo vien tren).");
    }

    void test_rectangle_layering_order_cell_paragraph_highlight() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        CoreLogic::PaginatedParagraphFragment paragraph_fragment;
        paragraph_fragment.container_width_in_points = 180.0f;
        paragraph_fragment.fragment_lines_height_in_points = 20.0f;
        paragraph_fragment.shading_fill = "CCCCCC";

        CoreLogic::MeasuredLine line;
        line.line_height_in_points = 20.0f;
        line.baseline_offset_from_line_top_in_points = 15.0f;
        CoreLogic::MeasuredTextRunFragment run;
        run.rendered_text_content = "Highlight";
        run.measured_width_in_points = 50.0f;
        run.highlight_color = "FFFF00";
        line.text_fragments.push_back(run);
        paragraph_fragment.lines.push_back(line);

        CoreLogic::PlacedContentBlock cell_block;
        cell_block.block_fragment = paragraph_fragment;

        CoreLogic::PaginatedTableCellFragment cell;
        cell.resolved_width_in_points = 200.0f;
        cell.shading_fill = "AAAAAA";
        cell.placed_blocks.push_back(cell_block);

        CoreLogic::PaginatedTableRowFragment row;
        row.resolved_row_fragment_height_in_points = 30.0f;
        row.cell_fragments.push_back(cell);

        CoreLogic::PaginatedTableFragment table;
        table.total_table_width_in_points = 200.0f;
        table.fragment_rows_height_in_points = 30.0f;
        table.row_fragments.push_back(row);

        CoreLogic::PlacedContentBlock table_placed;
        table_placed.block_fragment = table;
        page.placed_blocks.push_back(table_placed);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        const auto& rectangles = output.output_pages[0].rectangle_blocks;
        assert_condition(rectangles.size() == 3, "Test 3: Phai co dung 3 lop hinh chu nhat nen.");
        assert_condition(rectangles[0].fill_color == "AAAAAA"
            && rectangles[1].fill_color == "CCCCCC"
            && rectangles[2].fill_color == "FFFF00",
            "Test 3: Thu tu lop ve nen phai la Cell -> Paragraph -> Highlight.");
    }

    void test_table_row_span_geometry_and_border_deduplication() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        CoreLogic::PaginatedTableFragment table;
        table.total_table_width_in_points = 200.0f;
        table.fragment_rows_height_in_points = 60.0f;
        table.has_border_lines = true;
        table.border_line_thickness = 1.0f;

        // Hàng 0: Cột 0 gộp dọc 2 hàng (cao 60pt), Cột 1 thường (cao 30pt)
        CoreLogic::PaginatedTableRowFragment row0;
        row0.original_row_index = 0;
        row0.resolved_row_fragment_height_in_points = 30.0f;

        CoreLogic::PaginatedTableCellFragment cell00;
        cell00.relative_coordinate_x = 0.0f;
        cell00.resolved_width_in_points = 100.0f;
        cell00.row_span = 2;
        cell00.shading_fill = "DDEEFF";
        row0.cell_fragments.push_back(cell00);

        CoreLogic::PaginatedTableCellFragment cell01;
        cell01.relative_coordinate_x = 100.0f;
        cell01.resolved_width_in_points = 100.0f;
        cell01.row_span = 1;
        row0.cell_fragments.push_back(cell01);
        table.row_fragments.push_back(row0);

        // Hàng 1: Chỉ có Cột 1 (cao 30pt)
        CoreLogic::PaginatedTableRowFragment row1;
        row1.original_row_index = 1;
        row1.resolved_row_fragment_height_in_points = 30.0f;

        CoreLogic::PaginatedTableCellFragment cell11;
        cell11.relative_coordinate_x = 100.0f;
        cell11.resolved_width_in_points = 100.0f;
        cell11.row_span = 1;
        row1.cell_fragments.push_back(cell11);
        table.row_fragments.push_back(row1);

        CoreLogic::PlacedContentBlock table_placed;
        table_placed.block_fragment = table;
        page.placed_blocks.push_back(table_placed);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages[0].rectangle_blocks.size() == 1, "Test 4: Thieu nen o row_span.");
        assert_condition(approximately_equal(output.output_pages[0].rectangle_blocks[0].height_in_points, 60.0f),
            "Test 4: Chieu cao nen o row_span phai om tron 2 hang (60pt).");

        // Kiểm tra không có đường kẻ ngang nào chạy qua giữa ô cột 0 tại y = 770 - 30 = 740
        for (const CoreLogic::OutputLine& line : output.output_pages[0].line_blocks) {
            const bool is_middle_horizontal = approximately_equal(line.start_coordinate_y, 740.0f)
                && approximately_equal(line.end_coordinate_y, 740.0f);
            if (is_middle_horizontal == true) {
                assert_condition(line.start_coordinate_x >= 171.9f,
                    "Test 4: Duong ke ngang giua bang khong duoc dam xuyen qua o gop doc cot 0.");
            }
        }
    }

    void test_nested_table_coordinate_transformation() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        // Bảng con nằm trong ô của bảng cha
        CoreLogic::PaginatedParagraphFragment inner_para;
        inner_para.container_width_in_points = 80.0f;
        inner_para.fragment_lines_height_in_points = 15.0f;
        CoreLogic::MeasuredLine inner_line;
        inner_line.line_height_in_points = 15.0f;
        inner_line.baseline_offset_from_line_top_in_points = 12.0f;
        CoreLogic::MeasuredTextRunFragment inner_run;
        inner_run.rendered_text_content = "Nested";
        inner_run.measured_width_in_points = 40.0f;
        inner_line.text_fragments.push_back(inner_run);
        inner_para.lines.push_back(inner_line);

        CoreLogic::PlacedContentBlock inner_para_placed;
        inner_para_placed.block_fragment = inner_para;

        CoreLogic::PaginatedTableCellFragment inner_cell;
        inner_cell.resolved_width_in_points = 100.0f;
        inner_cell.applied_padding_left_in_points = 5.0f;
        inner_cell.applied_padding_top_in_points = 5.0f;
        inner_cell.placed_blocks.push_back(inner_para_placed);

        CoreLogic::PaginatedTableRowFragment inner_row;
        inner_row.resolved_row_fragment_height_in_points = 25.0f;
        inner_row.cell_fragments.push_back(inner_cell);

        CoreLogic::PaginatedTableFragment inner_table;
        inner_table.total_table_width_in_points = 100.0f;
        inner_table.fragment_rows_height_in_points = 25.0f;
        inner_table.row_fragments.push_back(inner_row);

        CoreLogic::PlacedContentBlock inner_table_placed;
        inner_table_placed.block_fragment = inner_table;

        CoreLogic::PaginatedTableCellFragment outer_cell;
        outer_cell.relative_coordinate_x = 10.0f;
        outer_cell.resolved_width_in_points = 150.0f;
        outer_cell.applied_padding_left_in_points = 10.0f;
        outer_cell.applied_padding_top_in_points = 10.0f;
        outer_cell.placed_blocks.push_back(inner_table_placed);

        CoreLogic::PaginatedTableRowFragment outer_row;
        outer_row.resolved_row_fragment_height_in_points = 50.0f;
        outer_row.cell_fragments.push_back(outer_cell);

        CoreLogic::PaginatedTableFragment outer_table;
        outer_table.relative_coordinate_x = 20.0f;
        outer_table.total_table_width_in_points = 160.0f;
        outer_table.fragment_rows_height_in_points = 50.0f;
        outer_table.row_fragments.push_back(outer_row);

        CoreLogic::PlacedContentBlock outer_placed;
        outer_placed.block_fragment = outer_table;
        page.placed_blocks.push_back(outer_placed);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages[0].text_blocks.size() == 1, "Test 5: Thieu chu trong bang long.");
        // X = margin_left(72) + outer_table(20) + outer_cell(10) + outer_pad(10) + inner_pad(5) = 117
        // Y = content_top(770) - outer_pad(10) - inner_pad(5) - baseline(12) = 743
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[0].coordinate_x, 117.0f),
            "Test 5: Toa do X bang long sai.");
        assert_condition(approximately_equal(output.output_pages[0].text_blocks[0].coordinate_y, 743.0f),
            "Test 5: Toa do Y bang long sai.");
    }

    void test_inline_and_floating_images_and_invalid_flag() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        CoreLogic::PaginatedImageBlock inline_image;
        inline_image.image_file_path = "missing.png";
        inline_image.relative_coordinate_x = 50.0f;
        inline_image.measured_width_in_points = 100.0f;
        inline_image.measured_height_in_points = 40.0f;
        inline_image.applied_space_before_in_points = 10.0f;
        inline_image.is_layout_valid = false;
        inline_image.diagnostic_error_message = "Missing file";

        CoreLogic::PlacedContentBlock placed;
        placed.offset_from_container_top_in_points = 0.0f;
        placed.occupied_height_in_points = 50.0f;
        placed.block_fragment = inline_image;
        page.placed_blocks.push_back(placed);

        CoreLogic::PaginatedFloatingImage floating_image;
        floating_image.image_file_path = "watermark.png";
        floating_image.relative_coordinate_x = 0.0f;
        floating_image.anchor_offset_from_content_top_in_points = 20.0f;
        floating_image.measured_width_in_points = 60.0f;
        floating_image.measured_height_in_points = 30.0f;
        floating_image.floating_properties.offset_x_in_points = 200.0f;
        floating_image.floating_properties.offset_y_in_points = 15.0f;
        floating_image.is_layout_valid = true;
        page.floating_images.push_back(floating_image);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages[0].image_blocks.size() == 2, "Test 6: Phai co 2 anh dau ra.");
        // Inline: x = 72 + 50 = 122; bottom_y = 770 - 10 - 40 = 720
        assert_condition(approximately_equal(output.output_pages[0].image_blocks[0].coordinate_x, 122.0f), "Test 6: Inline X sai.");
        assert_condition(approximately_equal(output.output_pages[0].image_blocks[0].coordinate_y, 720.0f), "Test 6: Inline Y sai.");
        assert_condition(output.output_pages[0].image_blocks[0].is_layout_valid == false, "Test 6: Phai giu co is_layout_valid = false.");
        // Floating: x = 72 + 200 = 272; bottom_y = 770 - 20 - 15 - 30 = 705
        assert_condition(approximately_equal(output.output_pages[0].image_blocks[1].coordinate_x, 272.0f), "Test 6: Floating X sai.");
        assert_condition(approximately_equal(output.output_pages[0].image_blocks[1].coordinate_y, 705.0f), "Test 6: Floating Y sai.");
        assert_condition(output.output_pages[0].image_blocks[1].is_floating == true, "Test 6: Co floating sai.");
    }

    CoreLogic::NormalizedHeaderFooterBand create_simple_text_band(
        const std::string& label_text,
        CoreLogic::HeaderFooterReference::ReferenceType reference_type,
        bool is_footer
    ) {
        CoreLogic::NormalizedHeaderFooterBand band;
        band.reference_type = reference_type;
        band.is_footer = is_footer;

        CoreLogic::NormalizedParagraph paragraph;
        paragraph.line_spacing_multiplier = 1.0f;
        CoreLogic::NormalizedTextRun run;
        run.text_content = label_text;
        run.font_family = "Arial";
        run.font_size = 10.0f;
        paragraph.text_runs.push_back(run);

        CoreLogic::NormalizedBlock block;
        block.block_element = paragraph;
        band.content_blocks.push_back(block);
        return band;
    }

    void test_header_footer_slot_selection_first_even_default() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::NormalizedHeaderFooterSlots slots;
        slots.first_page_header = create_simple_text_band("FIRST_H", CoreLogic::HeaderFooterReference::ReferenceType::First, false);
        slots.even_page_header = create_simple_text_band("EVEN_H", CoreLogic::HeaderFooterReference::ReferenceType::Even, false);
        slots.default_header = create_simple_text_band("DEFAULT_H", CoreLogic::HeaderFooterReference::ReferenceType::Default, false);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 3;
        for (std::size_t page_num = 1; page_num <= 3; ++page_num) {
            CoreLogic::PaginatedPage page = create_base_paginated_page(page_num, 0, page_num, 3);
            page.section_header_footer_slots = slots;
            document.pages.push_back(page);
        }

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages.size() == 3, "Test 7: Phai co 3 trang.");
        assert_condition(output.output_pages[0].text_blocks.front().text_content == "FIRST_H", "Test 7: Trang 1 phai dung First header.");
        assert_condition(output.output_pages[1].text_blocks.front().text_content == "EVEN_H", "Test 7: Trang 2 phai dung Even header.");
        assert_condition(output.output_pages[2].text_blocks.front().text_content == "DEFAULT_H", "Test 7: Trang 3 phai dung Default header.");
        assert_condition(output.output_pages[0].text_blocks.front().block_origin == CoreLogic::ContentBlockOrigin::HeaderBand,
            "Test 7: Origin phai la HeaderBand.");
    }

    void test_title_page_header_footer_flag() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::NormalizedHeaderFooterSlots slots;
        slots.default_header = create_simple_text_band(
            "DEFAULT_H",
            CoreLogic::HeaderFooterReference::ReferenceType::Default,
            false
        );
        slots.default_footer = create_simple_text_band(
            "DEFAULT_F",
            CoreLogic::HeaderFooterReference::ReferenceType::Default,
            true
        );

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 2;
        for (std::size_t page_num = 1; page_num <= 2; ++page_num) {
            CoreLogic::PaginatedPage page = create_base_paginated_page(page_num, 0, page_num, 2);
            page.page_setup.extension_attributes["different_first_page_header_footer"] = true;
            page.section_header_footer_slots = slots;
            document.pages.push_back(page);
        }

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages.size() == 2, "Test 13: Phai co 2 trang.");
        assert_condition(output.output_pages[0].text_blocks.empty(),
            "Test 13: Trang dau khong dung default header/footer neu titlePg bat va khong co band rieng.");
        assert_condition(output.output_pages[1].text_blocks.size() == 2,
            "Test 13: Cac trang tiep theo phai xuat default header va footer.");
        assert_condition(output.output_pages[1].text_blocks[0].text_content == "DEFAULT_H" &&
                         output.output_pages[1].text_blocks[1].text_content == "DEFAULT_F",
            "Test 13: Cac band default phai duoc chon sau trang dau.");
    }

    void test_page_border_emission_and_display_mode() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PageBorders borders;
        borders.offset_from = CoreLogic::PageBorders::OffsetFrom::Page;
        borders.display_mode = CoreLogic::PageBorders::DisplayMode::FirstPage;
        borders.top = { true, true, 4.0f, 10.0f, "" };
        borders.bottom = { true, false, 1.0f, 10.0f, "" };
        borders.left = { true, false, 1.0f, 10.0f, "" };
        borders.right = { true, false, 1.0f, 10.0f, "" };

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 2;
        for (std::size_t page_num = 1; page_num <= 2; ++page_num) {
            CoreLogic::PaginatedPage page = create_base_paginated_page(page_num, 0, page_num, 2);
            page.page_setup.borders = borders;
            document.pages.push_back(page);
        }

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages.size() == 2, "Test 14: Phai co 2 trang.");
        const std::vector<CoreLogic::OutputLine>& first_page_lines = output.output_pages[0].line_blocks;
        assert_condition(first_page_lines.size() == 5,
            "Test 14: Trang dau phai co bon canh, trong do vien tren la duong doi.");
        assert_condition(approximately_equal(first_page_lines[0].start_coordinate_x, 10.0f) &&
                         approximately_equal(first_page_lines[0].start_coordinate_y, 832.0f) &&
                         approximately_equal(first_page_lines[0].end_coordinate_x, 585.0f),
            "Test 14: Vien tren phai cach mep trang 10pt.");
        assert_condition(approximately_equal(first_page_lines[1].start_coordinate_y, 827.4f) &&
                         approximately_equal(first_page_lines[1].line_thickness, 1.4f),
            "Test 14: Vien tren doi phai co duong trong voi inset va do day dung.");
        assert_condition(output.output_pages[1].line_blocks.empty(),
            "Test 14: Vien chi danh cho trang dau khong duoc xuat o trang tiep theo.");
    }

    void test_footer_dynamic_fields_and_multi_paragraph_non_overlap() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::NormalizedHeaderFooterBand footer_band;
        footer_band.is_footer = true;
        footer_band.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;

        // Đoạn 1 trong Footer: "Trang " + PAGE + "/" + NUMPAGES + " (" + SECTIONPAGES + ")"
        CoreLogic::NormalizedParagraph line1_para;
        line1_para.line_spacing_multiplier = 1.0f;
        CoreLogic::NormalizedTextRun run_page;
        run_page.text_content = "0";
        run_page.font_family = "Arial";
        run_page.font_size = 10.0f;
        run_page.dynamic_field_type = CoreLogic::DynamicFieldType::PageNumber;
        line1_para.text_runs.push_back(run_page);

        CoreLogic::NormalizedTextRun run_total = run_page;
        run_total.dynamic_field_type = CoreLogic::DynamicFieldType::TotalPages;
        line1_para.text_runs.push_back(run_total);

        CoreLogic::NormalizedTextRun run_section = run_page;
        run_section.dynamic_field_type = CoreLogic::DynamicFieldType::SectionPages;
        line1_para.text_runs.push_back(run_section);

        CoreLogic::NormalizedBlock block1;
        block1.block_element = line1_para;
        footer_band.content_blocks.push_back(block1);

        // Đoạn 2 trong Footer để kiểm chứng 2 đoạn không đè tọa độ Y lên nhau
        CoreLogic::NormalizedParagraph line2_para;
        line2_para.line_spacing_multiplier = 1.0f;
        CoreLogic::NormalizedTextRun run_line2;
        run_line2.text_content = "FooterLine2";
        run_line2.font_family = "Arial";
        run_line2.font_size = 10.0f;
        line2_para.text_runs.push_back(run_line2);

        CoreLogic::NormalizedBlock block2;
        block2.block_element = line2_para;
        footer_band.content_blocks.push_back(block2);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 5;
        CoreLogic::PaginatedPage page = create_base_paginated_page(4, 1, 1, 2);
        page.section_header_footer_slots.default_footer = footer_band;
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        const auto& texts = output.output_pages[0].text_blocks;
        assert_condition(texts.size() >= 2, "Test 8: Footer phai xuat du cac khoi chu.");

        bool found_page_number = false;
        bool found_total_pages = false;
        bool found_section_pages = false;
        float first_para_y = 0.0f;
        float second_para_y = 0.0f;

        for (const CoreLogic::OutputTextBlock& text_block : texts) {
            assert_condition(text_block.block_origin == CoreLogic::ContentBlockOrigin::FooterBand,
                "Test 8: Origin phai la FooterBand.");
            if (text_block.text_content.find("4") != std::string::npos) {
                found_page_number = true;
                first_para_y = text_block.coordinate_y;
            }
            if (text_block.text_content.find("5") != std::string::npos) {
                found_total_pages = true;
            }
            if (text_block.text_content.find("2") != std::string::npos && text_block.text_content != "FooterLine2") {
                found_section_pages = true;
            }
            if (text_block.text_content == "FooterLine2") {
                second_para_y = text_block.coordinate_y;
            }
        }

        assert_condition(found_page_number && found_total_pages && found_section_pages,
            "Test 8: Phai dien dung gia tri PAGE=4, NUMPAGES=5, SECTIONPAGES=2.");
        assert_condition(first_para_y > second_para_y + 1.0f,
            "Test 8: Hai doan trong Footer khong duoc de len nhau (doan 1 phai cao hon doan 2).");
        assert_condition(second_para_y >= 36.0f - 0.1f,
            "Test 8: Chan trang phai nam phia tren footer_distance (36pt).");
    }

    void test_body_dynamic_field_substitution() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::ReserveBlankSpace);
        CoreLogic::LayoutEmitter emitter(measurer);

        CoreLogic::PaginatedDocument document;
        document.total_page_count = 7;
        CoreLogic::PaginatedPage page = create_base_paginated_page(3, 0, 3, 7);

        CoreLogic::PaginatedParagraphFragment paragraph;
        paragraph.container_width_in_points = 400.0f;
        paragraph.fragment_lines_height_in_points = 15.0f;
        CoreLogic::MeasuredLine line;
        line.line_height_in_points = 15.0f;
        line.baseline_offset_from_line_top_in_points = 12.0f;
        CoreLogic::MeasuredTextRunFragment run;
        run.rendered_text_content = "PLACEHOLDER";
        run.dynamic_field_type = CoreLogic::DynamicFieldType::TotalPages;
        run.measured_width_in_points = 20.0f;
        line.text_fragments.push_back(run);
        paragraph.lines.push_back(line);

        CoreLogic::PlacedContentBlock placed;
        placed.block_fragment = paragraph;
        page.placed_blocks.push_back(placed);
        document.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(document);
        assert_condition(output.output_pages[0].text_blocks.size() == 1, "Test 9: Phai co 1 khoi chu.");
        assert_condition(output.output_pages[0].text_blocks[0].text_content == "7",
            "Test 9: Truong dong trong than bai phai duoc dien thanh 7.");
        assert_condition(output.output_pages[0].text_blocks[0].block_origin == CoreLogic::ContentBlockOrigin::DocumentBody,
            "Test 9: Origin phai la DocumentBody.");
    }

    void test_full_four_phase_layout_engine_pipeline() {
        CoreLogic::DocumentDataInput input;
        input.page_setup = create_standard_page_setup();

        CoreLogic::HeaderFooterPart footer_part;
        footer_part.part_name = "word/footer1.xml";
        footer_part.relationship_id = "rIdFooter1";
        footer_part.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;
        footer_part.is_footer = true;

        CoreLogic::InputParagraph footer_para;
        footer_para.paragraph_format.line_spacing_multiplier = 1.0f;
        CoreLogic::InputTextRun footer_run;
        footer_run.text_content = "1";
        footer_run.font_family = "Arial";
        footer_run.font_size = 10.0f;
        footer_run.dynamic_field_type = CoreLogic::DynamicFieldType::PageNumber;
        footer_para.text_runs.push_back(footer_run);
        CoreLogic::DocumentBlock footer_block;
        footer_block.block_element = footer_para;
        footer_part.content.push_back(footer_block);
        input.header_footer_parts.push_back(footer_part);

        // Trang 1 + ngắt trang sau -> Trang 2
        CoreLogic::InputParagraph page1_para;
        page1_para.paragraph_format.line_spacing_multiplier = 1.15f;
        page1_para.paragraph_format.page_break_after = true;
        CoreLogic::InputTextRun page1_run;
        page1_run.text_content = "Noi dung trang mot";
        page1_run.font_family = "Arial";
        page1_run.font_size = 12.0f;
        page1_para.text_runs.push_back(page1_run);
        CoreLogic::DocumentBlock page1_block;
        page1_block.block_element = page1_para;
        input.document_blocks.push_back(page1_block);

        CoreLogic::InputParagraph page2_para;
        page2_para.paragraph_format.line_spacing_multiplier = 1.15f;
        CoreLogic::InputTextRun page2_run;
        page2_run.text_content = "Noi dung trang hai";
        page2_run.font_family = "Arial";
        page2_run.font_size = 12.0f;
        page2_para.text_runs.push_back(page2_run);
        CoreLogic::DocumentBlock page2_block;
        page2_block.block_element = page2_para;
        input.document_blocks.push_back(page2_block);

        CoreLogic::LayoutEngine engine;
        const CoreLogic::DocumentDataOutput output = engine.calculate_document_layout(input);

        assert_condition(output.output_pages.size() == 2, "Test 10: Day chuyen 4 pha phai xuat dung 2 trang.");

        bool page1_has_footer_1 = false;
        for (const CoreLogic::OutputTextBlock& text_block : output.output_pages[0].text_blocks) {
            if (text_block.block_origin == CoreLogic::ContentBlockOrigin::FooterBand && text_block.text_content == "1") {
                page1_has_footer_1 = true;
            }
        }
        bool page2_has_footer_2 = false;
        for (const CoreLogic::OutputTextBlock& text_block : output.output_pages[1].text_blocks) {
            if (text_block.block_origin == CoreLogic::ContentBlockOrigin::FooterBand && text_block.text_content == "2") {
                page2_has_footer_2 = true;
            }
        }

        assert_condition(page1_has_footer_1 && page2_has_footer_2,
            "Test 10: Day chuyen 4 pha phai danh so trang Footer chinh xac (1 va 2).");
    }

    void test_highlight_underline_merging_and_glyph_box_height() {
        CoreLogic::FreeTypeHarfBuzzMetricsProvider metrics_provider;
        CoreLogic::LayoutMeasurer measurer(metrics_provider, CoreLogic::MissingFontPolicy::SubstituteWithWarning);
        CoreLogic::LayoutEmitter emitter(measurer);

        // 1. Gop Highlight va Gach chan thanh 1 rectangle / 1 text_block lien mach
        CoreLogic::NormalizedParagraph decorated_paragraph;
        decorated_paragraph.line_spacing_multiplier = 1.2f;

        CoreLogic::NormalizedTextRun underline_run;
        underline_run.text_content = "| Gạch chân ";
        underline_run.font_family = "Noto Sans";
        underline_run.font_size = 11.0f;
        underline_run.is_underline = true;
        decorated_paragraph.text_runs.push_back(underline_run);

        CoreLogic::NormalizedTextRun highlight_run;
        highlight_run.text_content = "| Tô sáng vàng";
        highlight_run.font_family = "Noto Sans";
        highlight_run.font_size = 11.0f;
        CoreLogic::TextRunDecorationProperties highlight_decor;
        highlight_decor.highlight_color = "#FEF08A";
        highlight_run.decoration_properties = highlight_decor;
        decorated_paragraph.text_runs.push_back(highlight_run);

        std::vector<CoreLogic::LayoutDiagnosticRecord> diagnostics;
        const CoreLogic::MeasuredParagraph measured_decorated =
            measurer.measure_paragraph(decorated_paragraph, 450.0f, diagnostics);

        // 2. Tach biet line_height (Exact 760pt) khoi layout_height_in_points (~15pt)
        CoreLogic::NormalizedParagraph exact_oversized_paragraph;
        exact_oversized_paragraph.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Exact;
        exact_oversized_paragraph.line_spacing_in_points = 760.0f;
        CoreLogic::NormalizedTextRun plain_run;
        plain_run.text_content = "Exact760";
        plain_run.font_family = "Noto Sans";
        plain_run.font_size = 11.0f;
        exact_oversized_paragraph.text_runs.push_back(plain_run);

        const CoreLogic::MeasuredParagraph measured_exact =
            measurer.measure_paragraph(exact_oversized_paragraph, 450.0f, diagnostics);

        CoreLogic::PaginatedDocument paginated_doc;
        paginated_doc.total_page_count = 1;
        CoreLogic::PaginatedPage page = create_base_paginated_page(1);

        CoreLogic::PaginatedParagraphFragment frag_decorated;
        frag_decorated.lines = measured_decorated.measured_lines;
        frag_decorated.container_width_in_points = 450.0f;
        frag_decorated.fragment_lines_height_in_points = measured_decorated.total_lines_height_in_points;
        CoreLogic::PlacedContentBlock placed_decorated;
        placed_decorated.offset_from_container_top_in_points = 0.0f;
        placed_decorated.occupied_height_in_points = measured_decorated.total_lines_height_in_points;
        placed_decorated.block_fragment = frag_decorated;
        page.placed_blocks.push_back(placed_decorated);

        CoreLogic::PaginatedParagraphFragment frag_exact;
        frag_exact.lines = measured_exact.measured_lines;
        frag_exact.container_width_in_points = 450.0f;
        frag_exact.fragment_lines_height_in_points = measured_exact.total_lines_height_in_points;
        CoreLogic::PlacedContentBlock placed_exact;
        placed_exact.offset_from_container_top_in_points = measured_decorated.total_lines_height_in_points;
        placed_exact.occupied_height_in_points = measured_exact.total_lines_height_in_points;
        placed_exact.block_fragment = frag_exact;
        page.placed_blocks.push_back(placed_exact);
        paginated_doc.pages.push_back(page);

        const CoreLogic::DocumentDataOutput output = emitter.emit_paginated_document(paginated_doc);
        std::size_t yellow_rect_count = 0;
        for (const CoreLogic::OutputRectangle& rect : output.output_pages[0].rectangle_blocks) {
            if (rect.fill_color == "#FEF08A") {
                ++yellow_rect_count;
            }
        }
        assert_condition(yellow_rect_count == 1,
            "Test 11: Cum '| To sang vang' phai duoc gop thanh dung 1 OutputRectangle #FEF08A.");

        std::size_t underlined_block_count = 0;
        bool found_merged_underline = false;
        bool found_compact_exact_box = false;
        for (const CoreLogic::OutputTextBlock& text_block : output.output_pages[0].text_blocks) {
            if (text_block.is_underline) {
                ++underlined_block_count;
                if (text_block.text_content.find("Gạch chân") != std::string::npos) {
                    found_merged_underline = true;
                }
            }
            if (text_block.text_content == "Exact760") {
                found_compact_exact_box = (text_block.layout_height_in_points > 5.0f &&
                                           text_block.layout_height_in_points <= 25.0f);
            }
        }
        assert_condition(underlined_block_count == 1 && found_merged_underline,
            "Test 11: Cum gach chan phai gop thanh dung 1 OutputTextBlock lien mach.");
        assert_condition(found_compact_exact_box,
            "Test 11: Dong Exact(760pt) phai tra layout_height_in_points theo glyph thuc (~15pt), khong phai 760pt.");
    }

    void test_orphan_row_span_continuation_inherits_shading() {
        CoreLogic::DocumentDataInput input;
        input.page_setup = create_standard_page_setup();

        CoreLogic::InputTable table;
        table.grid_column_widths = { 160.0f, 291.0f };
        table.has_border_lines = true;
        table.border_line_thickness = 0.75f;

        CoreLogic::TableRow row0;
        row0.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
        row0.height_in_points = 420.0f;
        CoreLogic::TableCell span_cell;
        span_cell.width_in_points = 160.0f;
        span_cell.row_span = 2;
        span_cell.shading_fill = "#FEF2F2";
        CoreLogic::InputParagraph span_para;
        span_para.paragraph_format.line_spacing_multiplier = 1.15f;
        CoreLogic::InputTextRun span_run;
        span_run.text_content = "Span owner";
        span_run.font_family = "Noto Sans";
        span_run.font_size = 10.0f;
        span_para.text_runs.push_back(span_run);
        span_cell.cell_contents.push_back({ span_para });
        row0.table_cells.push_back(span_cell);

        CoreLogic::TableCell right0 = span_cell;
        right0.width_in_points = 291.0f;
        right0.row_span = 1;
        right0.shading_fill = "";
        row0.table_cells.push_back(right0);

        CoreLogic::TableRow row1;
        row1.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
        row1.height_in_points = 420.0f;
        CoreLogic::TableCell cont_cell;
        cont_cell.width_in_points = 160.0f;
        cont_cell.row_span = 0;
        row1.table_cells.push_back(cont_cell);
        row1.table_cells.push_back(right0);

        table.table_rows.push_back(row0);
        table.table_rows.push_back(row1);
        input.document_blocks.push_back({ table });

        CoreLogic::LayoutEngine engine;
        const CoreLogic::DocumentDataOutput output = engine.calculate_document_layout(input);
        assert_condition(output.output_pages.size() == 2,
            "Test 12: Bang row_span=2 qua kho (420+420) phai tach thanh 2 trang.");

        bool page2_has_inherited_shading = false;
        for (const CoreLogic::OutputRectangle& rect : output.output_pages[1].rectangle_blocks) {
            if (rect.fill_color == "#FEF2F2" && approximately_equal(rect.width_in_points, 160.0f, 1.0f) &&
                rect.height_in_points >= 400.0f) {
                page2_has_inherited_shading = true;
            }
        }
        assert_condition(page2_has_inherited_shading,
            "Test 12: O row_span=0 mo coi o trang 2 phai ke thua mau nen #FEF2F2 tu o chu.");
    }

} // namespace

int main() {
    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Off,
        false,
        false
    );

    try {
        test_top_down_to_pdf_coordinates_and_baseline_shifts();
        test_split_paragraph_shading_and_borders();
        test_rectangle_layering_order_cell_paragraph_highlight();
        test_table_row_span_geometry_and_border_deduplication();
        test_nested_table_coordinate_transformation();
        test_inline_and_floating_images_and_invalid_flag();
        test_header_footer_slot_selection_first_even_default();
        test_title_page_header_footer_flag();
        test_page_border_emission_and_display_mode();
        test_footer_dynamic_fields_and_multi_paragraph_non_overlap();
        test_body_dynamic_field_substitution();
        test_full_four_phase_layout_engine_pipeline();
        test_highlight_underline_merging_and_glyph_box_height();
        test_orphan_row_span_continuation_inherits_shading();
    } catch (const std::exception& exception_instance) {
        std::cerr << "CoreEmitterTests failed: " << exception_instance.what() << "\n";
        return 1;
    }

    std::cout << "CoreEmitterTests passed (14/14).\n";
    return 0;
}