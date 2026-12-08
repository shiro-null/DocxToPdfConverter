#include "core/d2p/LayoutLogger.h"
#include "core/d2p/LayoutPaginator.h"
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

    CoreLogic::MeasuredSection create_standard_section(
        std::size_t section_index,
        float content_width = 450.0f,
        float content_height = 100.0f
    ) {
        CoreLogic::MeasuredSection section;
        section.section_index = section_index;
        section.page_setup.page_width_in_points = content_width + 144.0f;
        section.page_setup.page_height_in_points = content_height + 144.0f;
        section.page_setup.margin_left_in_points = 72.0f;
        section.page_setup.margin_right_in_points = 72.0f;
        section.page_setup.margin_top_in_points = 72.0f;
        section.page_setup.margin_bottom_in_points = 72.0f;
        section.content_area_width_in_points = content_width;
        section.content_area_height_in_points = content_height;
        section.is_section_valid = true;
        return section;
    }

    CoreLogic::MeasuredParagraph create_measured_paragraph(
        std::size_t line_count,
        float line_height,
        float space_before = 0.0f,
        float space_after = 0.0f
    ) {
        CoreLogic::MeasuredParagraph paragraph;
        paragraph.container_width_in_points = 450.0f;
        paragraph.space_before_in_points = space_before;
        paragraph.space_after_in_points = space_after;
        paragraph.is_paragraph_valid = true;

        for (std::size_t line_index = 0; line_index < line_count; ++line_index) {
            CoreLogic::MeasuredLine line;
            line.line_height_in_points = line_height;
            line.line_ascent_in_points = line_height * 0.8f;
            line.line_descent_in_points = -line_height * 0.2f;
            line.baseline_offset_from_line_top_in_points = line_height * 0.8f;
            line.is_last_line_of_paragraph = (line_index + 1 == line_count);
            CoreLogic::MeasuredTextRunFragment fragment;
            fragment.rendered_text_content = "Line_" + std::to_string(line_index);
            fragment.measured_width_in_points = 100.0f;
            line.text_fragments.push_back(fragment);
            paragraph.measured_lines.push_back(line);
        }

        paragraph.total_lines_height_in_points = static_cast<float>(line_count) * line_height;
        paragraph.total_height_including_spacing_in_points =
            space_before + paragraph.total_lines_height_in_points + space_after;
        return paragraph;
    }

    CoreLogic::MeasuredTableCell create_text_cell(
        std::size_t column_index,
        float width,
        std::size_t line_count,
        float line_height,
        float padding_vertical = 0.0f,
        int row_span = 1
    ) {
        CoreLogic::MeasuredTableCell cell;
        cell.grid_column_start_index = column_index;
        cell.column_span = 1;
        cell.row_span = row_span;
        cell.relative_coordinate_x = static_cast<float>(column_index) * width;
        cell.resolved_width_in_points = width;
        cell.padding_top_in_points = padding_vertical;
        cell.padding_bottom_in_points = padding_vertical;

        CoreLogic::MeasuredBlock paragraph_block;
        paragraph_block.block_element = create_measured_paragraph(line_count, line_height);
        cell.measured_blocks.push_back(paragraph_block);
        cell.measured_content_height_in_points = static_cast<float>(line_count) * line_height;
        cell.natural_cell_height_in_points = cell.measured_content_height_in_points + (2.0f * padding_vertical);
        return cell;
    }

    void test_paragraph_split_and_margin_collapse() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        // Đoạn 1: 4 dòng x 20pt = 80pt + space_after 10pt -> vừa trang 1 (90pt)
        CoreLogic::MeasuredBlock first_block;
        first_block.block_element = create_measured_paragraph(4, 20.0f, 0.0f, 10.0f);
        section.measured_body_blocks.push_back(first_block);

        // Đoạn 2: space_before 15pt + 3 dòng x 20pt -> không lọt phần còn lại (10pt) nên sang trang 2 và co space_before về 0
        CoreLogic::MeasuredBlock second_block;
        second_block.block_element = create_measured_paragraph(3, 20.0f, 15.0f, 0.0f);
        section.measured_body_blocks.push_back(second_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 1: Phai tao dung 2 trang.");
        assert_condition(result.pages[1].placed_blocks.size() == 1, "Test 1: Trang 2 phai co 1 khoi.");
        const auto* second_fragment = std::get_if<CoreLogic::PaginatedParagraphFragment>(&result.pages[1].placed_blocks[0].block_fragment);
        assert_condition(second_fragment != nullptr, "Test 1: Khoi trang 2 phai la doan van.");
        assert_condition(approximately_equal(second_fragment->applied_space_before_in_points, 0.0f),
            "Test 1: space_before phai duoc co ve 0 sau tran trang tu dong.");
    }

    void test_space_after_clipping_does_not_push_paragraph() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        // Nội dung 95pt + space_after 20pt = 115pt > 100pt, nhưng nội dung 95pt vẫn vừa trang 1
        CoreLogic::MeasuredBlock block;
        block.block_element = create_measured_paragraph(1, 95.0f, 0.0f, 20.0f);
        section.measured_body_blocks.push_back(block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 1, "Test 2: space_after khong duoc day doan van sang trang moi.");
    }

    void test_widow_orphan_control() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        // Chiếm 40pt đầu trang, còn 60pt (vừa 3 dòng x 20pt)
        CoreLogic::MeasuredBlock filler;
        filler.block_element = create_measured_paragraph(2, 20.0f);
        section.measured_body_blocks.push_back(filler);

        // Đoạn 4 dòng x 20pt bật widow_orphan_control: nếu lấy 3 dòng sẽ còn 1 dòng widow -> phải kéo lùi thành 2 + 2
        CoreLogic::MeasuredParagraph widow_paragraph = create_measured_paragraph(4, 20.0f);
        CoreLogic::ParagraphPaginationRules rules;
        rules.widow_orphan_control = true;
        widow_paragraph.pagination_rules = rules;
        CoreLogic::MeasuredBlock widow_block;
        widow_block.block_element = widow_paragraph;
        section.measured_body_blocks.push_back(widow_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 3: Phai chia thanh 2 trang.");
        const auto* top_fragment = std::get_if<CoreLogic::PaginatedParagraphFragment>(&result.pages[0].placed_blocks[1].block_fragment);
        const auto* bottom_fragment = std::get_if<CoreLogic::PaginatedParagraphFragment>(&result.pages[1].placed_blocks[0].block_fragment);
        assert_condition(top_fragment != nullptr && bottom_fragment != nullptr, "Test 3: Thieu manh doan van.");
        assert_condition(top_fragment->lines.size() == 2 && bottom_fragment->lines.size() == 2,
            "Test 3: widow_orphan_control phai keo lui de chia 2-2 thay vi 3-1.");
        assert_condition(top_fragment->is_first_fragment == true && top_fragment->is_last_fragment == false,
            "Test 3: Co manh dau sai.");
        assert_condition(bottom_fragment->is_first_fragment == false && bottom_fragment->is_last_fragment == true,
            "Test 3: Co manh cuoi sai.");
    }

    void test_keep_lines_and_keep_with_next_chain() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        // Chiếm 70pt, còn 30pt
        CoreLogic::MeasuredBlock filler;
        filler.block_element = create_measured_paragraph(1, 70.0f);
        section.measured_body_blocks.push_back(filler);

        // Tiêu đề 20pt có keep_with_next -> vừa 30pt nhưng đoạn sau (20pt) không vừa -> phải đẩy cả tiêu đề sang trang 2
        CoreLogic::MeasuredParagraph heading = create_measured_paragraph(1, 20.0f);
        CoreLogic::ParagraphPaginationRules heading_rules;
        heading_rules.keep_with_next = true;
        heading.pagination_rules = heading_rules;
        CoreLogic::MeasuredBlock heading_block;
        heading_block.block_element = heading;
        section.measured_body_blocks.push_back(heading_block);

        CoreLogic::MeasuredBlock body_block;
        body_block.block_element = create_measured_paragraph(2, 20.0f);
        section.measured_body_blocks.push_back(body_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 4: Phai tao 2 trang.");
        assert_condition(result.pages[0].placed_blocks.size() == 1, "Test 4: Tieu de khong duoc nam bo vo o cuoi trang 1.");
        assert_condition(result.pages[1].placed_blocks.size() == 2, "Test 4: Tieu de va doan than phai di chung sang trang 2.");
    }

    void test_explicit_page_breaks_without_trailing_blank_page() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        CoreLogic::MeasuredParagraph first = create_measured_paragraph(1, 20.0f);
        CoreLogic::ParagraphPaginationRules first_rules;
        first_rules.page_break_after = true;
        first.pagination_rules = first_rules;
        CoreLogic::MeasuredBlock first_block;
        first_block.block_element = first;
        section.measured_body_blocks.push_back(first_block);

        // Đoạn cuối cũng có page_break_after nhưng không có khối theo sau -> không được đẻ trang trắng thứ 3
        CoreLogic::MeasuredParagraph second = create_measured_paragraph(1, 20.0f);
        CoreLogic::ParagraphPaginationRules second_rules;
        second_rules.page_break_after = true;
        second.pagination_rules = second_rules;
        CoreLogic::MeasuredBlock second_block;
        second_block.block_element = second;
        section.measured_body_blocks.push_back(second_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 5: Khong duoc tao trang trang du o cuoi tai lieu.");
    }

    void test_table_header_repetition_and_synchronous_row_split() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 400.0f, 100.0f);

        CoreLogic::MeasuredTable table;
        table.total_table_width_in_points = 400.0f;
        table.resolved_column_widths = { 200.0f, 200.0f };

        // Hàng tiêu đề cao 20pt
        CoreLogic::MeasuredTableRow header_row;
        header_row.row_index = 0;
        header_row.is_header_row = true;
        header_row.resolved_row_height_in_points = 20.0f;
        header_row.measured_cells.push_back(create_text_cell(0, 200.0f, 1, 20.0f));
        header_row.measured_cells.push_back(create_text_cell(1, 200.0f, 1, 20.0f));
        table.measured_rows.push_back(header_row);

        // Hàng dữ liệu cao 120pt (cột 0 có 6 dòng x 20pt, cột 1 có 2 dòng x 20pt), cho phép cắt
        CoreLogic::MeasuredTableRow long_row;
        long_row.row_index = 1;
        long_row.cannot_split_across_pages = false;
        long_row.resolved_row_height_in_points = 120.0f;
        long_row.measured_cells.push_back(create_text_cell(0, 200.0f, 6, 20.0f));
        long_row.measured_cells.push_back(create_text_cell(1, 200.0f, 2, 20.0f));
        table.measured_rows.push_back(long_row);

        CoreLogic::MeasuredBlock table_block;
        table_block.block_element = table;
        section.measured_body_blocks.push_back(table_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 6: Bang dai phai cat sang dung 2 trang.");

        const auto* page1_table = std::get_if<CoreLogic::PaginatedTableFragment>(&result.pages[0].placed_blocks[0].block_fragment);
        const auto* page2_table = std::get_if<CoreLogic::PaginatedTableFragment>(&result.pages[1].placed_blocks[0].block_fragment);
        assert_condition(page1_table != nullptr && page2_table != nullptr, "Test 6: Thieu manh bang.");
        assert_condition(page1_table->row_fragments.size() == 2, "Test 6: Trang 1 phai co 1 tieu de + 1 manh hang.");
        assert_condition(page2_table->row_fragments.size() == 2, "Test 6: Trang 2 phai lap lai 1 tieu de + 1 manh hang du.");
        assert_condition(page2_table->row_fragments[0].is_repeated_header_row == true, "Test 6: Hang dau trang 2 phai la tieu de lap.");

        // Trang 1 còn 80pt sau tiêu đề -> cột 0 lấy 4 dòng (80pt), cột 1 lấy hết 2 dòng; Trang 2 cột 0 lấy 2 dòng còn lại (40pt)
        const auto* page1_col0_para = std::get_if<CoreLogic::PaginatedParagraphFragment>(
            &page1_table->row_fragments[1].cell_fragments[0].placed_blocks[0].block_fragment
        );
        const auto* page2_col0_para = std::get_if<CoreLogic::PaginatedParagraphFragment>(
            &page2_table->row_fragments[1].cell_fragments[0].placed_blocks[0].block_fragment
        );
        assert_condition(page1_col0_para != nullptr && page2_col0_para != nullptr, "Test 6: Thieu noi dung cot 0.");
        assert_condition(page1_col0_para->lines.size() == 4 && page2_col0_para->lines.size() == 2,
            "Test 6: Cat dong bo cot 0 phai chia thanh 4 dong trang 1 va 2 dong trang 2.");
        assert_condition(page2_table->row_fragments[1].cell_fragments[1].placed_blocks.empty() == true,
            "Test 6: Cot 1 da het noi dung o trang 1 nen sang trang 2 phai rong.");
    }

    void test_table_row_span_group_kept_together() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 400.0f, 100.0f);

        // Chiếm 60pt đầu trang, còn 40pt
        CoreLogic::MeasuredBlock filler;
        filler.block_element = create_measured_paragraph(1, 60.0f);
        section.measured_body_blocks.push_back(filler);

        CoreLogic::MeasuredTable table;
        table.total_table_width_in_points = 400.0f;
        table.resolved_column_widths = { 200.0f, 200.0f };

        // Cụm 2 hàng dính row_span tổng cao 60pt (30 + 30): không vừa 40pt nhưng vừa 1 trang 100pt -> bưng cả cụm sang trang 2
        CoreLogic::MeasuredTableRow row0;
        row0.row_index = 0;
        row0.resolved_row_height_in_points = 30.0f;
        row0.measured_cells.push_back(create_text_cell(0, 200.0f, 1, 30.0f, 0.0f, 2));
        row0.measured_cells.push_back(create_text_cell(1, 200.0f, 1, 30.0f));
        table.measured_rows.push_back(row0);

        CoreLogic::MeasuredTableRow row1;
        row1.row_index = 1;
        row1.has_active_row_span_continuation = true;
        row1.resolved_row_height_in_points = 30.0f;
        row1.measured_cells.push_back(create_text_cell(1, 200.0f, 1, 30.0f));
        table.measured_rows.push_back(row1);

        CoreLogic::MeasuredBlock table_block;
        table_block.block_element = table;
        section.measured_body_blocks.push_back(table_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 7: Cum row_span phai chuyen sang trang 2.");
        assert_condition(result.pages[0].placed_blocks.size() == 1, "Test 7: Trang 1 chi con doan van dem.");
        const auto* page2_table = std::get_if<CoreLogic::PaginatedTableFragment>(&result.pages[1].placed_blocks[0].block_fragment);
        assert_condition(page2_table != nullptr && page2_table->row_fragments.size() == 2,
            "Test 7: Ca 2 hang trong cum row_span phai di chung sang trang 2.");
    }

    void test_floating_image_does_not_consume_vertical_flow() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 100.0f);

        CoreLogic::MeasuredImage floating;
        floating.image_file_path = "logo.png";
        floating.measured_width_in_points = 100.0f;
        floating.measured_height_in_points = 80.0f;
        floating.is_floating = true;
        floating.total_flow_height_in_points = 0.0f;
        CoreLogic::FloatingImageProperties floating_props;
        floating_props.offset_x_in_points = 250.0f;
        floating_props.offset_y_in_points = 10.0f;
        floating.floating_properties = floating_props;

        CoreLogic::MeasuredBlock image_block;
        image_block.block_element = floating;
        section.measured_body_blocks.push_back(image_block);

        CoreLogic::MeasuredBlock paragraph_block;
        paragraph_block.block_element = create_measured_paragraph(1, 30.0f);
        section.measured_body_blocks.push_back(paragraph_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 1, "Test 8: Anh floating khong duoc day trang.");
        assert_condition(result.pages[0].floating_images.size() == 1, "Test 8: Phai co 1 anh floating.");
        assert_condition(approximately_equal(result.pages[0].placed_blocks[0].offset_from_container_top_in_points, 0.0f),
            "Test 8: Doan van sau anh floating phai bat dau tu offset 0.");
    }

    void test_forward_progress_guard_on_oversized_line() {
        CoreLogic::MeasuredDocument document;
        CoreLogic::MeasuredSection section = create_standard_section(0, 450.0f, 50.0f);

        // Một dòng duy nhất cao 120pt > chiều cao trang 50pt
        CoreLogic::MeasuredBlock oversized_block;
        oversized_block.block_element = create_measured_paragraph(1, 120.0f);
        section.measured_body_blocks.push_back(oversized_block);
        document.sections.push_back(section);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 1, "Test 9: Phai ep dat tren 1 trang, khong lap vo han.");
        assert_condition(result.diagnostic_records.empty() == false, "Test 9: Phai ghi Warning khi ep tien trinh.");
    }

    void test_multi_section_page_numbering_and_attribute_preservation() {
        CoreLogic::MeasuredDocument document;
        document.extension_attributes.set_attribute("doc_tag", std::string("phase3_check"));

        CoreLogic::MeasuredSection section0 = create_standard_section(0, 450.0f, 100.0f);
        CoreLogic::MeasuredBlock block0;
        block0.block_element = create_measured_paragraph(1, 40.0f);
        section0.measured_body_blocks.push_back(block0);
        document.sections.push_back(section0);

        CoreLogic::MeasuredSection section1 = create_standard_section(1, 500.0f, 100.0f);
        CoreLogic::MeasuredBlock block1;
        block1.block_element = create_measured_paragraph(1, 40.0f);
        section1.measured_body_blocks.push_back(block1);
        document.sections.push_back(section1);

        CoreLogic::LayoutPaginator paginator;
        const CoreLogic::PaginatedDocument result = paginator.paginate_measured_document(document);

        assert_condition(result.total_page_count == 2, "Test 10: 2 section phai tao toi thieu 2 trang.");
        assert_condition(result.pages[0].global_page_number == 1 && result.pages[0].is_even_page == false, "Test 10: So trang 1 sai.");
        assert_condition(result.pages[1].global_page_number == 2 && result.pages[1].is_even_page == true, "Test 10: So trang 2 sai.");
        assert_condition(result.pages[1].is_first_page_of_section == true && result.pages[1].page_number_within_section == 1,
            "Test 10: Section 2 phai dat lai page_number_within_section ve 1.");
        assert_condition(result.extension_attributes.get_string_or("doc_tag", "") == "phase3_check",
            "Test 10: Mat thuoc tinh dong extension_attributes.");
    }

} // namespace

int main() {
    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Off,
        false,
        false
    );

    try {
        test_paragraph_split_and_margin_collapse();
        test_space_after_clipping_does_not_push_paragraph();
        test_widow_orphan_control();
        test_keep_lines_and_keep_with_next_chain();
        test_explicit_page_breaks_without_trailing_blank_page();
        test_table_header_repetition_and_synchronous_row_split();
        test_table_row_span_group_kept_together();
        test_floating_image_does_not_consume_vertical_flow();
        test_forward_progress_guard_on_oversized_line();
        test_multi_section_page_numbering_and_attribute_preservation();
    } catch (const std::exception& exception_instance) {
        std::cerr << "CorePaginatorTests failed: " << exception_instance.what() << "\n";
        return 1;
    }

    std::cout << "CorePaginatorTests passed (10/10).\n";
    return 0;
}