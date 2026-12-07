#include "core/d2p/DocumentData.h"
#include "core/d2p/DocumentNormalizer.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/NormalizedDocument.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <variant>

namespace {

    void require(bool condition, const char* failure_message) {
        if (!condition) {
            throw std::runtime_error(failure_message);
        }
    }

    CoreLogic::PageSetup make_valid_a4_page_setup() {
        CoreLogic::PageSetup page_setup;
        page_setup.page_width_in_points = 595.28f;
        page_setup.page_height_in_points = 841.89f;
        page_setup.margin_left_in_points = 72.0f;
        page_setup.margin_right_in_points = 72.0f;
        page_setup.margin_top_in_points = 72.0f;
        page_setup.margin_bottom_in_points = 72.0f;
        return page_setup;
    }

    CoreLogic::InputTextRun make_valid_text_run(
        const std::string& text_content,
        const std::string& font_family = "Times New Roman",
        float font_size = 12.0f
    ) {
        CoreLogic::InputTextRun text_run;
        text_run.text_content = text_content;
        text_run.font_family = font_family;
        text_run.font_size = font_size;
        return text_run;
    }

    bool has_diagnostic_with_severity(
        const CoreLogic::NormalizedDocument& normalized_document,
        CoreLogic::DiagnosticSeverityLevel target_severity
    ) {
        for (const CoreLogic::LayoutDiagnosticRecord& record : normalized_document.diagnostic_records) {
            if (record.severity_level == target_severity) {
                return true;
            }
        }
        return false;
    }

    // Ca 1: Tai lieu toi thieu hop le (tuong tu --demo trong main.cpp)
    void test_valid_minimal_demo_document() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputParagraph header_paragraph;
        header_paragraph.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
        header_paragraph.paragraph_format.space_after_in_points = 20.0f;

        CoreLogic::InputTextRun header_run = make_valid_text_run(
            "BAO CAO THU TIEU CHUAN LAYOUT ENGINE 2D",
            "Times New Roman",
            18.0f
        );
        header_run.is_bold = true;
        header_paragraph.text_runs.push_back(header_run);

        CoreLogic::DocumentBlock block;
        block.block_element = header_paragraph;
        input_document.document_blocks.push_back(block);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument normalized_document = normalizer.normalize_document(input_document);

        require(!normalized_document.has_critical_errors, "Demo document must not have critical errors.");
        require(!has_diagnostic_with_severity(normalized_document, CoreLogic::DiagnosticSeverityLevel::Error),
                "Demo document must not produce Error diagnostics.");
        require(!has_diagnostic_with_severity(normalized_document, CoreLogic::DiagnosticSeverityLevel::Critical),
                "Demo document must not produce Critical diagnostics.");
        require(normalized_document.sections.size() == 1, "Demo document must produce 1 section.");
        require(normalized_document.sections[0].is_section_valid, "Demo section must be valid.");
        require(normalized_document.sections[0].body_blocks.size() == 1, "Demo section must keep 1 body block.");

        const auto& normalized_paragraph = std::get<CoreLogic::NormalizedParagraph>(
            normalized_document.sections[0].body_blocks[0].block_element
        );
        require(normalized_paragraph.line_spacing_rule == CoreLogic::ParagraphFormat::LineSpacingRule::Proportional,
                "Proportional rule must be preserved.");
        require(normalized_paragraph.line_spacing_multiplier == 0.0f,
                "Zero Proportional multiplier must be preserved without fabrication.");
        require(!normalized_paragraph.contains_tab_character, "Paragraph without tab must not flag tab usage.");
        require(!normalized_paragraph.has_valid_default_tab_stop, "Default tab stop must remain false when 0.0f.");
    }

    // Ca 2: Sai PageSetup (width <= 0, le am, le lon hon trang, NaN)
    void test_invalid_page_setup_zero_trust() {
        CoreLogic::DocumentNormalizer normalizer;

        {
            CoreLogic::DocumentDataInput input_zero_width;
            input_zero_width.page_setup = make_valid_a4_page_setup();
            input_zero_width.page_setup.page_width_in_points = 0.0f;
            const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_zero_width);
            require(result.has_critical_errors, "Zero page width must trigger critical error.");
            require(result.sections.size() == 1 && !result.sections[0].is_section_valid,
                    "Section with width <= 0 must be invalid.");
            require(result.sections[0].page_setup.page_width_in_points == 0.0f,
                    "Normalizer must not fabricate default A4 page width.");
        }

        {
            CoreLogic::DocumentDataInput input_negative_margin;
            input_negative_margin.page_setup = make_valid_a4_page_setup();
            input_negative_margin.page_setup.margin_left_in_points = -10.0f;
            const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_negative_margin);
            require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Error),
                    "Negative margin must produce Error diagnostic.");
            require(!result.sections[0].is_section_valid,
                    "Section with negative margin must be marked invalid.");
        }

        {
            CoreLogic::DocumentDataInput input_oversized_margins;
            input_oversized_margins.page_setup = make_valid_a4_page_setup();
            input_oversized_margins.page_setup.margin_left_in_points = 350.0f;
            input_oversized_margins.page_setup.margin_right_in_points = 300.0f;
            const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_oversized_margins);
            require(result.has_critical_errors, "Content width <= 0 must trigger critical error.");
            require(!result.sections[0].is_section_valid,
                    "Section with margins exceeding page width must be invalid.");
        }

        {
            CoreLogic::DocumentDataInput input_nan_height;
            input_nan_height.page_setup = make_valid_a4_page_setup();
            input_nan_height.page_setup.page_height_in_points = std::numeric_limits<float>::quiet_NaN();
            const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_nan_height);
            require(result.has_critical_errors, "NaN page height must trigger critical error.");
            require(!result.sections[0].is_section_valid,
                    "Section with NaN page height must be invalid.");
        }
    }

    // Ca 3: Phat hien xung dot huong giay & le dau/chan trang
    void test_page_setup_semantic_warnings() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();
        input_document.page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Landscape;
        input_document.page_setup.header_distance_in_points = 80.0f;
        input_document.page_setup.footer_distance_in_points = 72.0f;

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        require(!result.has_critical_errors, "Semantic page setup warnings must not trigger critical errors.");
        require(result.sections.size() == 1 && result.sections[0].is_section_valid,
                "Section with only semantic warnings must remain valid.");
        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Warning),
                "Mismatched orientation and header/footer distances must emit Warnings.");
    }

    // Ca 4: Thieu phong/co chu tren InputTextRun co noi dung
    void test_missing_font_or_size_on_visible_run() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputParagraph paragraph;
        paragraph.text_runs.push_back(make_valid_text_run("Missing font", "", 12.0f));
        paragraph.text_runs.push_back(make_valid_text_run("Zero size", "Arial", 0.0f));
        paragraph.text_runs.push_back(make_valid_text_run("\n\t", "", 0.0f));

        CoreLogic::DocumentBlock block;
        block.block_element = paragraph;
        input_document.document_blocks.push_back(block);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Error),
                "Visible run with missing font or size must emit Error.");

        const auto& normalized_paragraph = std::get<CoreLogic::NormalizedParagraph>(
            result.sections[0].body_blocks[0].block_element
        );
        require(!normalized_paragraph.text_runs[0].is_run_valid, "Run with empty font_family must be invalid.");
        require(normalized_paragraph.text_runs[0].font_family.empty(), "Empty font_family must not be fabricated.");
        require(!normalized_paragraph.text_runs[1].is_run_valid, "Run with font_size <= 0 must be invalid.");
        require(normalized_paragraph.text_runs[1].font_size == 0.0f, "Zero font_size must not be fabricated.");
        require(normalized_paragraph.text_runs[2].is_run_valid, "Control-only run (\\n\\t) must remain valid.");
    }

    // Ca 5: Vi pham quy tac Tab va sap xep tab_stops
    void test_tab_rule_and_sorting() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputParagraph missing_tab_interval_paragraph;
        missing_tab_interval_paragraph.text_runs.push_back(make_valid_text_run("A\tB"));

        CoreLogic::InputParagraph unsorted_tabs_paragraph;
        unsorted_tabs_paragraph.paragraph_format.default_tab_stop_interval_in_points = 36.0f;
        unsorted_tabs_paragraph.paragraph_format.tab_stops.push_back({ 144.0f, CoreLogic::TabStop::AlignmentType::Right, CoreLogic::TabStop::LeaderType::Dot });
        unsorted_tabs_paragraph.paragraph_format.tab_stops.push_back({ -15.0f, CoreLogic::TabStop::AlignmentType::Left, CoreLogic::TabStop::LeaderType::None });
        unsorted_tabs_paragraph.paragraph_format.tab_stops.push_back({ 36.0f, CoreLogic::TabStop::AlignmentType::Left, CoreLogic::TabStop::LeaderType::None });
        unsorted_tabs_paragraph.paragraph_format.tab_stops.push_back({ std::numeric_limits<float>::quiet_NaN(), CoreLogic::TabStop::AlignmentType::Center, CoreLogic::TabStop::LeaderType::None });
        unsorted_tabs_paragraph.paragraph_format.tab_stops.push_back({ 72.0f, CoreLogic::TabStop::AlignmentType::Center, CoreLogic::TabStop::LeaderType::None });
        unsorted_tabs_paragraph.text_runs.push_back(make_valid_text_run("Col1\tCol2"));

        CoreLogic::DocumentBlock first_block;
        first_block.block_element = missing_tab_interval_paragraph;
        CoreLogic::DocumentBlock second_block;
        second_block.block_element = unsorted_tabs_paragraph;
        input_document.document_blocks.push_back(first_block);
        input_document.document_blocks.push_back(second_block);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Error),
                "Missing tab interval or invalid tab stop must emit Error.");

        const auto& first_normalized = std::get<CoreLogic::NormalizedParagraph>(
            result.sections[0].body_blocks[0].block_element
        );
        require(first_normalized.contains_tab_character, "First paragraph must detect tab character.");
        require(!first_normalized.has_valid_default_tab_stop, "Must not fabricate 36.0f default tab stop.");
        require(first_normalized.default_tab_stop_interval_in_points == 0.0f,
                "Default tab stop interval must remain 0.0f when absent.");

        const auto& second_normalized = std::get<CoreLogic::NormalizedParagraph>(
            result.sections[0].body_blocks[1].block_element
        );
        require(second_normalized.sorted_tab_stops.size() == 3, "Invalid tab stops must be removed.");
        require(second_normalized.sorted_tab_stops[0].position_in_points == 36.0f &&
                second_normalized.sorted_tab_stops[1].position_in_points == 72.0f &&
                second_normalized.sorted_tab_stops[2].position_in_points == 144.0f,
                "Valid tab stops must be sorted ascending.");
    }

    // Ca 6: Anh loi theo luat Fail-Visible
    void test_image_fail_visible_rules() {
        const std::filesystem::path temporary_image_path =
            std::filesystem::temp_directory_path() / "core_normalizer_test_temp_image.bin";
        {
            std::ofstream file_stream(temporary_image_path, std::ios::binary);
            file_stream << "IMG";
        }

        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputImage missing_file_image;
        missing_file_image.image_file_path = "/nonexistent/core_normalizer_missing_image.png";
        missing_file_image.width_in_points = 120.0f;
        missing_file_image.height_in_points = 80.0f;

        CoreLogic::InputImage zero_dimension_image;
        zero_dimension_image.image_file_path = temporary_image_path.string();
        zero_dimension_image.width_in_points = 0.0f;
        zero_dimension_image.height_in_points = 50.0f;
        zero_dimension_image.is_floating = false;
        zero_dimension_image.wrap_type = CoreLogic::InputImage::WrapType::Square;

        CoreLogic::DocumentBlock first_block;
        first_block.block_element = missing_file_image;
        CoreLogic::DocumentBlock second_block;
        second_block.block_element = zero_dimension_image;
        input_document.document_blocks.push_back(first_block);
        input_document.document_blocks.push_back(second_block);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        std::error_code remove_error;
        std::filesystem::remove(temporary_image_path, remove_error);

        const auto& normalized_missing = std::get<CoreLogic::NormalizedImage>(
            result.sections[0].body_blocks[0].block_element
        );
        require(!normalized_missing.is_image_file_valid, "Missing file must mark is_image_file_valid=false.");
        require(normalized_missing.are_dimensions_valid, "Valid positive dimensions must remain valid.");
        require(!normalized_missing.is_layout_valid, "Missing file must mark is_layout_valid=false.");
        require(normalized_missing.resolved_width_in_points == 120.0f &&
                normalized_missing.resolved_height_in_points == 80.0f,
                "Fail-Visible rule must preserve dimensions for placeholder reservation.");

        const auto& normalized_zero = std::get<CoreLogic::NormalizedImage>(
            result.sections[0].body_blocks[1].block_element
        );
        require(normalized_zero.is_image_file_valid, "Existing file must mark is_image_file_valid=true.");
        require(!normalized_zero.are_dimensions_valid, "Zero width must mark are_dimensions_valid=false.");
        require(!normalized_zero.is_layout_valid, "Invalid dimensions must mark is_layout_valid=false.");
        require(normalized_zero.resolved_width_in_points == 0.0f &&
                normalized_zero.resolved_height_in_points == 0.0f,
                "Invalid dimensions must be clamped to 0.0f.");
        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Warning),
                "Non-floating image with wrap_type != None must emit Warning.");
    }

    // Ca 7: Bang loi cau truc
    void test_table_structural_audits() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputTable empty_table;

        CoreLogic::InputTable malformed_table;
        CoreLogic::TableRow row;

        CoreLogic::TableCell cell_one;
        cell_one.width_in_points = 100.0f;
        cell_one.padding_left_in_points = -5.0f;
        cell_one.column_span = 0;
        CoreLogic::InputSectionBreak illegal_nested_break;
        illegal_nested_break.section_page_setup = make_valid_a4_page_setup();
        CoreLogic::DocumentBlock illegal_block;
        illegal_block.block_element = illegal_nested_break;
        CoreLogic::DocumentBlock valid_cell_paragraph;
        CoreLogic::InputParagraph cell_paragraph;
        cell_paragraph.text_runs.push_back(make_valid_text_run("Cell Text"));
        valid_cell_paragraph.block_element = cell_paragraph;
        cell_one.cell_contents.push_back(illegal_block);
        cell_one.cell_contents.push_back(valid_cell_paragraph);

        CoreLogic::TableCell cell_two_no_width;
        cell_two_no_width.width_in_points = 0.0f;
        cell_two_no_width.width_percent = 0.0f;

        CoreLogic::TableCell cell_three_percent;
        cell_three_percent.width_in_points = 0.0f;
        cell_three_percent.width_percent = 50.0f;

        row.table_cells.push_back(cell_one);
        row.table_cells.push_back(cell_two_no_width);
        row.table_cells.push_back(cell_three_percent);
        malformed_table.table_rows.push_back(row);

        CoreLogic::DocumentBlock empty_table_block;
        empty_table_block.block_element = empty_table;
        CoreLogic::DocumentBlock malformed_table_block;
        malformed_table_block.block_element = malformed_table;
        input_document.document_blocks.push_back(empty_table_block);
        input_document.document_blocks.push_back(malformed_table_block);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        const auto& normalized_empty = std::get<CoreLogic::NormalizedTable>(
            result.sections[0].body_blocks[0].block_element
        );
        require(!normalized_empty.is_table_valid, "Empty table must be marked invalid.");

        const auto& normalized_malformed = std::get<CoreLogic::NormalizedTable>(
            result.sections[0].body_blocks[1].block_element
        );
        require(normalized_malformed.table_rows.size() == 1, "Malformed table must keep 1 row.");
        const CoreLogic::NormalizedTableCell& out_cell_one = normalized_malformed.table_rows[0].table_cells[0];
        require(out_cell_one.padding_left_in_points == 0.0f, "Negative padding must be clamped to 0.0f.");
        require(out_cell_one.column_span == 1, "column_span < 1 must be clamped to 1.");
        require(out_cell_one.cell_blocks.size() == 1, "Nested InputSectionBreak inside cell must be skipped.");

        const CoreLogic::NormalizedTableCell& out_cell_two = normalized_malformed.table_rows[0].table_cells[1];
        require(!out_cell_two.is_cell_valid, "Cell without resolvable width must be marked invalid.");

        const CoreLogic::NormalizedTableCell& out_cell_three = normalized_malformed.table_rows[0].table_cells[2];
        require(out_cell_three.is_cell_valid && out_cell_three.resolved_width_in_points > 0.0f,
                "Cell with positive width_percent must resolve positive width.");
    }

    // Ca 8: Chia nhieu Section va gan Header/Footer theo relationship_id
    void test_multi_section_and_header_footer_binding() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::HeaderFooterPart header_part_1;
        header_part_1.relationship_id = "rId1";
        header_part_1.part_name = "header1.xml";
        header_part_1.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;
        header_part_1.is_footer = false;
        CoreLogic::InputParagraph header_1_paragraph;
        header_1_paragraph.text_runs.push_back(make_valid_text_run("Header 1"));
        header_part_1.content.push_back({ header_1_paragraph });

        CoreLogic::HeaderFooterPart footer_part_1;
        footer_part_1.relationship_id = "rId2";
        footer_part_1.part_name = "footer1.xml";
        footer_part_1.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;
        footer_part_1.is_footer = true;
        CoreLogic::InputParagraph footer_1_paragraph;
        footer_1_paragraph.text_runs.push_back(make_valid_text_run("Footer 1"));
        footer_part_1.content.push_back({ footer_1_paragraph });

        CoreLogic::HeaderFooterPart header_part_2;
        header_part_2.relationship_id = "rId3";
        header_part_2.part_name = "header2.xml";
        header_part_2.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::First;
        header_part_2.is_footer = false;
        CoreLogic::InputParagraph header_2_paragraph;
        header_2_paragraph.text_runs.push_back(make_valid_text_run("Header 2"));
        header_part_2.content.push_back({ header_2_paragraph });

        input_document.header_footer_parts.push_back(header_part_1);
        input_document.header_footer_parts.push_back(footer_part_1);
        input_document.header_footer_parts.push_back(header_part_2);

        CoreLogic::InputParagraph body_paragraph_1;
        body_paragraph_1.text_runs.push_back(make_valid_text_run("Section 1 Body"));
        input_document.document_blocks.push_back({ body_paragraph_1 });

        CoreLogic::InputSectionBreak section_break_1;
        section_break_1.section_page_setup = make_valid_a4_page_setup();
        section_break_1.header_part_references.push_back({ CoreLogic::HeaderFooterReference::ReferenceType::Default, "rId1" });
        section_break_1.footer_part_references.push_back({ CoreLogic::HeaderFooterReference::ReferenceType::Default, "rId2" });
        input_document.document_blocks.push_back({ section_break_1 });

        CoreLogic::InputParagraph body_paragraph_2;
        body_paragraph_2.text_runs.push_back(make_valid_text_run("Section 2 Body"));
        input_document.document_blocks.push_back({ body_paragraph_2 });

        CoreLogic::InputSectionBreak section_break_2;
        section_break_2.section_page_setup = make_valid_a4_page_setup();
        section_break_2.section_page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Landscape;
        section_break_2.section_page_setup.page_width_in_points = 841.89f;
        section_break_2.section_page_setup.page_height_in_points = 595.28f;
        section_break_2.header_part_references.push_back({ CoreLogic::HeaderFooterReference::ReferenceType::First, "rId3" });
        section_break_2.footer_part_references.push_back({ CoreLogic::HeaderFooterReference::ReferenceType::Default, "rIdMissing" });
        input_document.document_blocks.push_back({ section_break_2 });

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        require(result.sections.size() == 2, "Document with 2 trailing section breaks must produce 2 sections.");
        require(result.sections[0].header_footer_slots.default_header.has_value() &&
                result.sections[0].header_footer_slots.default_header->relationship_id == "rId1",
                "Section 0 must bind rId1 to default_header.");
        require(result.sections[0].header_footer_slots.default_footer.has_value() &&
                result.sections[0].header_footer_slots.default_footer->relationship_id == "rId2",
                "Section 0 must bind rId2 to default_footer.");
        require(result.sections[1].header_footer_slots.first_page_header.has_value() &&
                result.sections[1].header_footer_slots.first_page_header->relationship_id == "rId3",
                "Section 1 must bind rId3 to first_page_header.");
        require(!result.sections[1].header_footer_slots.default_footer.has_value(),
                "Broken footer reference must not bind a slot.");
        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Error),
                "Broken relationship_id reference must emit Error.");
    }

    // Ca 9: Chuyen tiep thuoc tinh dong (extension_attributes)
    void test_extension_attributes_passthrough() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();
        input_document.extension_attributes["doc_flag"] = true;
        input_document.extension_attributes["doc_version"] = 42;
        input_document.extension_attributes["doc_scale"] = 1.5f;
        input_document.extension_attributes["doc_origin"] = std::string("reader_v2");

        CoreLogic::InputParagraph paragraph;
        paragraph.paragraph_format.extension_attributes["para_keep"] = false;
        paragraph.paragraph_format.extension_attributes["para_priority"] = 7;
        paragraph.paragraph_format.extension_attributes["para_ratio"] = 0.75f;
        paragraph.paragraph_format.extension_attributes["para_tag"] = std::string("heading_special");
        paragraph.text_runs.push_back(make_valid_text_run("Test"));

        CoreLogic::InputTable table;
        CoreLogic::TableRow row;
        row.extension_attributes["row_locked"] = true;
        row.extension_attributes["row_rank"] = 3;
        row.extension_attributes["row_weight"] = 2.25f;
        row.extension_attributes["row_group"] = std::string("summary");
        CoreLogic::TableCell cell;
        cell.width_in_points = 150.0f;
        row.table_cells.push_back(cell);
        table.table_rows.push_back(row);

        input_document.document_blocks.push_back({ paragraph });
        input_document.document_blocks.push_back({ table });

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        require(result.extension_attributes.get_boolean_or("doc_flag", false) == true, "Document bool attribute mismatch.");
        require(result.extension_attributes.get_integer_or("doc_version", 0) == 42, "Document int attribute mismatch.");
        require(std::fabs(result.extension_attributes.get_float_or("doc_scale", 0.0f) - 1.5f) < 0.0001f,
                "Document float attribute mismatch.");
        require(result.extension_attributes.get_string_or("doc_origin", "") == "reader_v2",
                "Document string attribute mismatch.");

        const auto& normalized_paragraph = std::get<CoreLogic::NormalizedParagraph>(
            result.sections[0].body_blocks[0].block_element
        );
        require(normalized_paragraph.extension_attributes.get_boolean_or("para_keep", true) == false,
                "Paragraph bool attribute mismatch.");
        require(normalized_paragraph.extension_attributes.get_integer_or("para_priority", 0) == 7,
                "Paragraph int attribute mismatch.");
        require(std::fabs(normalized_paragraph.extension_attributes.get_float_or("para_ratio", 0.0f) - 0.75f) < 0.0001f,
                "Paragraph float attribute mismatch.");
        require(normalized_paragraph.extension_attributes.get_string_or("para_tag", "") == "heading_special",
                "Paragraph string attribute mismatch.");

        const auto& normalized_table = std::get<CoreLogic::NormalizedTable>(
            result.sections[0].body_blocks[1].block_element
        );
        const CoreLogic::DynamicAttributeContainer& row_attrs = normalized_table.table_rows[0].extension_attributes;
        require(row_attrs.get_boolean_or("row_locked", false) == true, "TableRow bool attribute mismatch.");
        require(row_attrs.get_integer_or("row_rank", 0) == 3, "TableRow int attribute mismatch.");
        require(std::fabs(row_attrs.get_float_or("row_weight", 0.0f) - 2.25f) < 0.0001f,
                "TableRow float attribute mismatch.");
        require(row_attrs.get_string_or("row_group", "") == "summary", "TableRow string attribute mismatch.");
    }

    // Ca 10: Contextual spacing & Dynamic field classification
    void test_contextual_spacing_and_dynamic_fields() {
        CoreLogic::DocumentDataInput input_document;
        input_document.page_setup = make_valid_a4_page_setup();

        CoreLogic::InputParagraph list_paragraph_1;
        list_paragraph_1.paragraph_format.contextual_spacing = true;
        list_paragraph_1.paragraph_format.style_identifier = "ListParagraph";
        list_paragraph_1.paragraph_format.space_after_in_points = 10.0f;
        list_paragraph_1.text_runs.push_back(make_valid_text_run("Muc 1"));

        CoreLogic::InputParagraph list_paragraph_2;
        list_paragraph_2.paragraph_format.contextual_spacing = true;
        list_paragraph_2.paragraph_format.style_identifier = "ListParagraph";
        list_paragraph_2.paragraph_format.space_before_in_points = 8.0f;
        list_paragraph_2.text_runs.push_back(make_valid_text_run("Muc 2"));

        CoreLogic::InputParagraph unknown_style_paragraph_1;
        unknown_style_paragraph_1.paragraph_format.contextual_spacing = true;
        unknown_style_paragraph_1.paragraph_format.space_after_in_points = 12.0f;
        unknown_style_paragraph_1.text_runs.push_back(make_valid_text_run("Khong co style 1"));

        CoreLogic::InputParagraph unknown_style_paragraph_2;
        unknown_style_paragraph_2.paragraph_format.contextual_spacing = true;
        unknown_style_paragraph_2.paragraph_format.space_before_in_points = 6.0f;
        unknown_style_paragraph_2.text_runs.push_back(make_valid_text_run("Khong co style 2"));

        input_document.document_blocks.push_back({ list_paragraph_1 });
        input_document.document_blocks.push_back({ list_paragraph_2 });
        input_document.document_blocks.push_back({ unknown_style_paragraph_1 });
        input_document.document_blocks.push_back({ unknown_style_paragraph_2 });

        CoreLogic::HeaderFooterPart footer_part;
        footer_part.is_footer = true;
        footer_part.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;
        CoreLogic::InputParagraph footer_paragraph;
        footer_paragraph.text_runs.push_back(make_valid_text_run(" PAGE "));
        footer_paragraph.text_runs.push_back(make_valid_text_run("1/2"));
        CoreLogic::InputTextRun conflicting_run = make_valid_text_run("1");
        conflicting_run.dynamic_field_type = CoreLogic::DynamicFieldType::PageNumber;
        conflicting_run.dynamic_field_instruction = "NUMPAGES";
        footer_paragraph.text_runs.push_back(conflicting_run);
        footer_part.content.push_back({ footer_paragraph });
        input_document.header_footer_parts.push_back(footer_part);

        CoreLogic::DocumentNormalizer normalizer;
        const CoreLogic::NormalizedDocument result = normalizer.normalize_document(input_document);

        const auto& out_p1 = std::get<CoreLogic::NormalizedParagraph>(result.sections[0].body_blocks[0].block_element);
        const auto& out_p2 = std::get<CoreLogic::NormalizedParagraph>(result.sections[0].body_blocks[1].block_element);
        require(out_p1.resolved_space_after_in_points == 0.0f && out_p2.resolved_space_before_in_points == 0.0f,
                "Matching contextual_spacing paragraphs with style_identifier must collapse spacing.");

        const auto& out_u1 = std::get<CoreLogic::NormalizedParagraph>(result.sections[0].body_blocks[2].block_element);
        const auto& out_u2 = std::get<CoreLogic::NormalizedParagraph>(result.sections[0].body_blocks[3].block_element);
        require(out_u1.resolved_space_after_in_points == 12.0f && out_u2.resolved_space_before_in_points == 6.0f,
                "Contextual spacing without style_identifier must preserve original spacing.");

        const auto& out_footer_paragraph = std::get<CoreLogic::NormalizedParagraph>(
            result.sections[0].header_footer_slots.default_footer->content_blocks[0].block_element
        );
        require(out_footer_paragraph.text_runs[0].dynamic_field_type == CoreLogic::DynamicFieldType::PageNumber,
                "Exact 'PAGE' fallback in footer must classify as PageNumber.");
        require(out_footer_paragraph.text_runs[1].dynamic_field_type == CoreLogic::DynamicFieldType::None,
                "Hardcoded '1/2' must NOT be guessed as a dynamic field.");
        require(has_diagnostic_with_severity(result, CoreLogic::DiagnosticSeverityLevel::Warning),
                "Dynamic field fallback and instruction conflict must emit Warnings.");
    }

} // namespace

int main() {
    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Off,
        false,
        false
    );

    try {
        test_valid_minimal_demo_document();
        test_invalid_page_setup_zero_trust();
        test_page_setup_semantic_warnings();
        test_missing_font_or_size_on_visible_run();
        test_tab_rule_and_sorting();
        test_image_fail_visible_rules();
        test_table_structural_audits();
        test_multi_section_and_header_footer_binding();
        test_extension_attributes_passthrough();
        test_contextual_spacing_and_dynamic_fields();
        std::cout << "CoreNormalizerTests passed (10/10).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "CoreNormalizerTests failure: " << error.what() << '\n';
        return 1;
    }
}
