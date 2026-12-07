#include "VisualHarnessScenarios.h"

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace VisualHarness {

    namespace {

        void append_uint32_big_endian(std::vector<unsigned char>& buffer, std::uint32_t value) {
            buffer.push_back(static_cast<unsigned char>((value >> 24) & 0xFF));
            buffer.push_back(static_cast<unsigned char>((value >> 16) & 0xFF));
            buffer.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
            buffer.push_back(static_cast<unsigned char>(value & 0xFF));
        }

        std::uint32_t calculate_crc32(const unsigned char* data_pointer, std::size_t byte_length) {
            std::uint32_t crc_value = 0xFFFFFFFFU;
            for (std::size_t byte_index = 0; byte_index < byte_length; ++byte_index) {
                crc_value ^= static_cast<std::uint32_t>(data_pointer[byte_index]);
                for (int bit_index = 0; bit_index < 8; ++bit_index) {
                    if ((crc_value & 1U) != 0U) {
                        crc_value = (crc_value >> 1) ^ 0xEDB88320U;
                    } else {
                        crc_value >>= 1;
                    }
                }
            }
            return crc_value ^ 0xFFFFFFFFU;
        }

        std::uint32_t calculate_adler32(const std::vector<unsigned char>& data_buffer) {
            constexpr std::uint32_t ADLER_MODULO = 65521U;
            std::uint32_t sum_low = 1U;
            std::uint32_t sum_high = 0U;
            for (unsigned char byte_value : data_buffer) {
                sum_low = (sum_low + static_cast<std::uint32_t>(byte_value)) % ADLER_MODULO;
                sum_high = (sum_high + sum_low) % ADLER_MODULO;
            }
            return (sum_high << 16) | sum_low;
        }

        void append_png_chunk(
            std::vector<unsigned char>& png_bytes,
            const char chunk_type[4],
            const std::vector<unsigned char>& chunk_data
        ) {
            append_uint32_big_endian(png_bytes, static_cast<std::uint32_t>(chunk_data.size()));
            const std::size_t type_offset = png_bytes.size();
            png_bytes.push_back(static_cast<unsigned char>(chunk_type[0]));
            png_bytes.push_back(static_cast<unsigned char>(chunk_type[1]));
            png_bytes.push_back(static_cast<unsigned char>(chunk_type[2]));
            png_bytes.push_back(static_cast<unsigned char>(chunk_type[3]));
            png_bytes.insert(png_bytes.end(), chunk_data.begin(), chunk_data.end());

            const std::uint32_t crc_value = calculate_crc32(
                png_bytes.data() + type_offset,
                4U + chunk_data.size()
            );
            append_uint32_big_endian(png_bytes, crc_value);
        }

        CoreLogic::PageSetup make_a4_portrait_page_setup() {
            CoreLogic::PageSetup page_setup;
            page_setup.page_width_in_points = 595.28f;
            page_setup.page_height_in_points = 841.89f;
            page_setup.margin_left_in_points = 60.0f;
            page_setup.margin_right_in_points = 60.0f;
            page_setup.margin_top_in_points = 72.0f;
            page_setup.margin_bottom_in_points = 72.0f;
            page_setup.header_distance_in_points = 30.0f;
            page_setup.footer_distance_in_points = 30.0f;
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Portrait;
            return page_setup;
        }

        CoreLogic::PageSetup make_a4_landscape_page_setup() {
            CoreLogic::PageSetup page_setup;
            page_setup.page_width_in_points = 841.89f;
            page_setup.page_height_in_points = 595.28f;
            page_setup.margin_left_in_points = 64.0f;
            page_setup.margin_right_in_points = 64.0f;
            page_setup.margin_top_in_points = 72.0f;
            page_setup.margin_bottom_in_points = 72.0f;
            page_setup.header_distance_in_points = 30.0f;
            page_setup.footer_distance_in_points = 30.0f;
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Landscape;
            return page_setup;
        }

        CoreLogic::InputTextRun make_text_run(
            const std::string& text_content,
            float font_size = 11.0f,
            bool is_bold = false,
            bool is_italic = false,
            const std::string& font_family = "Noto Sans"
        ) {
            CoreLogic::InputTextRun text_run;
            text_run.text_content = text_content;
            text_run.font_family = font_family;
            text_run.font_size = font_size;
            text_run.is_bold = is_bold;
            text_run.is_italic = is_italic;
            return text_run;
        }

        CoreLogic::InputParagraph make_simple_paragraph(
            const std::string& text_content,
            CoreLogic::ParagraphFormat::AlignmentType alignment = CoreLogic::ParagraphFormat::AlignmentType::Left,
            float font_size = 11.0f,
            bool is_bold = false,
            float space_before = 0.0f,
            float space_after = 6.0f
        ) {
            CoreLogic::InputParagraph paragraph;
            paragraph.paragraph_format.alignment_type = alignment;
            paragraph.paragraph_format.space_before_in_points = space_before;
            paragraph.paragraph_format.space_after_in_points = space_after;
            paragraph.paragraph_format.line_spacing_multiplier = 1.2f;
            paragraph.text_runs.push_back(make_text_run(text_content, font_size, is_bold));
            return paragraph;
        }

        CoreLogic::TableCell make_simple_table_cell(
            const std::string& cell_text,
            float width_in_points,
            const std::string& shading_fill = "",
            CoreLogic::TableCell::VerticalAlignment vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Top,
            bool is_bold = false
        ) {
            CoreLogic::TableCell cell;
            cell.width_in_points = width_in_points;
            cell.padding_left_in_points = 6.0f;
            cell.padding_right_in_points = 6.0f;
            cell.padding_top_in_points = 5.0f;
            cell.padding_bottom_in_points = 5.0f;
            cell.vertical_alignment = vertical_alignment;
            cell.shading_fill = shading_fill;
            cell.borders.top = { true, 0.75f, "#334155" };
            cell.borders.bottom = { true, 0.75f, "#334155" };
            cell.borders.left = { true, 0.75f, "#334155" };
            cell.borders.right = { true, 0.75f, "#334155" };

            CoreLogic::InputParagraph paragraph = make_simple_paragraph(
                cell_text,
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                10.0f,
                is_bold,
                0.0f,
                2.0f
            );
            cell.cell_contents.push_back({ paragraph });
            return cell;
        }

        // Kịch bản 1: Typography & tiếng Việt
        VisualScenarioDefinition build_scenario_01_typography_and_vietnamese() {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = "01_typography_and_vietnamese";
            scenario.scenario_title = "01 - Kiểu chữ, Tiếng Việt & Danh sách";
            scenario.scenario_description =
                "Kiểm chứng tiếng Việt có dấu nhiều dòng, 4 kiểu căn lề, thụt lề, chữ hoa toàn bộ, "
                "chữ hoa nhỏ, chỉ số trên/dưới, gạch chân, gạch ngang, tô nền và danh sách thụt lề treo.";
            scenario.missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup page_setup = make_a4_portrait_page_setup();
            scenario.input_document.page_setup = page_setup;
            scenario.section_page_setups.push_back(page_setup);

            auto& blocks = scenario.input_document.document_blocks;

            blocks.push_back({ make_simple_paragraph(
                "BÁO CÁO KIỂM THỬ TYPOGRAPHY TIẾNG VIỆT (CHUẨN UNICODE)",
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                16.0f,
                true,
                0.0f,
                12.0f
            ) });

            blocks.push_back({ make_simple_paragraph(
                "1. Căn trái (Left): Cộng hòa Xã hội Chủ nghĩa Việt Nam — Độc lập, Tự do, Hạnh phúc. "
                "Đoạn văn bản dài nhằm kiểm tra ngắt dòng tự nhiên trên tiếng Việt có dấu: ă â ê ô ơ ư đ "
                "cùng các thanh sắc, huyền, hỏi, ngã, nặng ở nhiều từ ghép phức tạp như khuỷu tay, ngoằn ngoèo.",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.0f,
                false,
                0.0f,
                8.0f
            ) });

            blocks.push_back({ make_simple_paragraph(
                "2. Căn giữa (Center): Trung tâm Kiểm định Kỹ thuật Bố cục Tài liệu — Dữ liệu mẫu hiển thị chính giữa khung lề khả dụng.",
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                11.0f,
                false,
                0.0f,
                8.0f
            ) });

            blocks.push_back({ make_simple_paragraph(
                "3. Căn phải (Right): Hà Nội, ngày 07 tháng 12 năm 2026 — Người lập báo cáo kỹ thuật.",
                CoreLogic::ParagraphFormat::AlignmentType::Right,
                11.0f,
                false,
                0.0f,
                8.0f
            ) });

            CoreLogic::InputParagraph justified_paragraph = make_simple_paragraph(
                "4. Căn đều hai bên (Justify) kèm thụt lề trái 24pt, thụt lề phải 18pt và thụt dòng đầu 20pt: "
                "Hệ thống đo phông FreeType kết hợp HarfBuzz thực hiện định hình ký tự chuẩn xác cho chữ tiếng Việt "
                "trước khi bộ ngắt dòng phân bổ khoảng trắng trên từng dòng không phải dòng cuối của đoạn văn bản này.",
                CoreLogic::ParagraphFormat::AlignmentType::Justify,
                11.0f,
                false,
                0.0f,
                10.0f
            );
            justified_paragraph.paragraph_format.indent_left_in_points = 24.0f;
            justified_paragraph.paragraph_format.indent_right_in_points = 18.0f;
            justified_paragraph.paragraph_format.indent_first_line_in_points = 20.0f;
            blocks.push_back({ justified_paragraph });

            // Định dạng run mở rộng
            CoreLogic::InputParagraph mixed_runs_paragraph;
            mixed_runs_paragraph.paragraph_format.space_after_in_points = 10.0f;
            mixed_runs_paragraph.paragraph_format.line_spacing_multiplier = 1.3f;
            mixed_runs_paragraph.paragraph_format.shading_fill = "#F1F5F9";

            CoreLogic::InputTextRun all_caps_run = make_text_run("chữ viết hoa toàn bộ tiếng việt đặng thái sơn ", 11.0f, true);
            all_caps_run.is_all_caps = true;
            mixed_runs_paragraph.text_runs.push_back(all_caps_run);

            CoreLogic::InputTextRun small_caps_run = make_text_run("Small Caps Tiếng Việt ", 11.0f);
            small_caps_run.is_small_caps = true;
            mixed_runs_paragraph.text_runs.push_back(small_caps_run);

            mixed_runs_paragraph.text_runs.push_back(make_text_run("H", 11.0f));
            CoreLogic::InputTextRun subscript_run = make_text_run("2", 11.0f);
            subscript_run.vertical_alignment = CoreLogic::VerticalAlignment::Subscript;
            mixed_runs_paragraph.text_runs.push_back(subscript_run);

            mixed_runs_paragraph.text_runs.push_back(make_text_run("O + x", 11.0f));
            CoreLogic::InputTextRun superscript_run = make_text_run("2", 11.0f);
            superscript_run.vertical_alignment = CoreLogic::VerticalAlignment::Superscript;
            mixed_runs_paragraph.text_runs.push_back(superscript_run);

            CoreLogic::InputTextRun underline_run = make_text_run(" | Gạch chân", 11.0f);
            underline_run.is_underline = true;
            underline_run.text_color = "#1D4ED8";
            mixed_runs_paragraph.text_runs.push_back(underline_run);

            CoreLogic::InputTextRun strike_run = make_text_run(" | Gạch ngang", 11.0f);
            strike_run.is_strikethrough = true;
            strike_run.text_color = "#B91C1C";
            mixed_runs_paragraph.text_runs.push_back(strike_run);

            CoreLogic::InputTextRun highlight_run = make_text_run(" | Tô sáng vàng", 11.0f);
            highlight_run.highlight_color = "#FEF08A";
            mixed_runs_paragraph.text_runs.push_back(highlight_run);

            blocks.push_back({ mixed_runs_paragraph });

            // Dòng trống tường minh ("\n")
            CoreLogic::InputParagraph empty_lines_paragraph;
            empty_lines_paragraph.paragraph_format.space_after_in_points = 6.0f;
            empty_lines_paragraph.text_runs.push_back(make_text_run("Dòng trước khoảng trống.\n\nDòng sau hai ký tự xuống dòng (\\n\\n).", 11.0f));
            blocks.push_back({ empty_lines_paragraph });

            // Danh sách thụt lề treo
            const char* list_items_text[3] = {
                "Mục danh sách thứ nhất: Văn bản đủ dài để xuống dòng thứ hai và kiểm tra rằng dòng thứ hai thẳng hàng tại indent_left chứ không đè lên nhãn đầu dòng.",
                "Mục danh sách thứ hai: Sử dụng thụt lề treo 18pt tại vị trí lề trái 36pt.",
                "Mục danh sách thứ ba: Kết thúc khối danh sách kiểm thử typography."
            };
            for (int item_index = 0; item_index < 3; ++item_index) {
                CoreLogic::InputParagraph list_item;
                list_item.paragraph_format.is_list_item = true;
                list_item.paragraph_format.list_prefix_text = std::to_string(item_index + 1) + ".";
                list_item.paragraph_format.indent_left_in_points = 36.0f;
                list_item.paragraph_format.hanging_indent_in_points = 18.0f;
                list_item.paragraph_format.space_after_in_points = 4.0f;
                list_item.paragraph_format.line_spacing_multiplier = 1.2f;
                list_item.text_runs.push_back(make_text_run(list_items_text[item_index], 11.0f));
                blocks.push_back({ list_item });
            }

            return scenario;
        }

        // Kịch bản 2: Tab Stops & Pagination Rules
        VisualScenarioDefinition build_scenario_02_tabs_and_pagination_rules() {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = "02_tabs_and_pagination_rules";
            scenario.scenario_title = "02 - Điểm dừng Tab & Luật phân trang";
            scenario.scenario_description =
                "Kiểm chứng TabStop (Left, Center, Right, Decimal) kể cả tràn lề phải tự xuống dòng, "
                "đoạn có shading + borders cắt đôi qua 2 trang, widow/orphan, keep_lines, keep_with_next, "
                "và page_break_before / page_break_after (kể cả ở đoạn cuối).";
            scenario.missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup page_setup = make_a4_portrait_page_setup();
            scenario.input_document.page_setup = page_setup;
            scenario.section_page_setups.push_back(page_setup);

            auto& blocks = scenario.input_document.document_blocks;

            blocks.push_back({ make_simple_paragraph(
                "KIỂM THỬ TAB STOPS VÀ LUẬT PHÂN TRANG",
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                15.0f,
                true,
                0.0f,
                10.0f
            ) });

            // Đoạn Tab đủ 4 kiểu
            const std::vector<CoreLogic::TabStop> four_type_tabs = {
                { 80.0f, CoreLogic::TabStop::AlignmentType::Left, CoreLogic::TabStop::LeaderType::None },
                { 220.0f, CoreLogic::TabStop::AlignmentType::Center, CoreLogic::TabStop::LeaderType::None },
                { 340.0f, CoreLogic::TabStop::AlignmentType::Decimal, CoreLogic::TabStop::LeaderType::None },
                { 465.0f, CoreLogic::TabStop::AlignmentType::Right, CoreLogic::TabStop::LeaderType::None }
            };

            const char* tab_rows[3] = {
                "STT\tKhoản mục\tTrung tâm\t125.50\tPhải 01",
                "01\tXét nghiệm\tChính giữa\t9.75\t1,250,000 VND",
                "02\tChẩn đoán\tCụm chữ dài vượt mốc\t1024.00\tCụm bên phải quá dài buộc phải tự xuống dòng nếu chạm lề phải khả dụng"
            };
            for (const char* row_text : tab_rows) {
                CoreLogic::InputParagraph tab_paragraph;
                tab_paragraph.paragraph_format.default_tab_stop_interval_in_points = 36.0f;
                tab_paragraph.paragraph_format.tab_stops = four_type_tabs;
                tab_paragraph.paragraph_format.space_after_in_points = 5.0f;
                tab_paragraph.paragraph_format.line_spacing_multiplier = 1.2f;
                tab_paragraph.text_runs.push_back(make_text_run(row_text, 10.5f));
                blocks.push_back({ tab_paragraph });
            }

            // Đẩy xuống gần cuối trang 1 để kiểm tra đoạn có shading + borders bị cắt đôi qua 2 trang
            for (int filler_index = 0; filler_index < 10; ++filler_index) {
                blocks.push_back({ make_simple_paragraph(
                    "Đoạn đệm số " + std::to_string(filler_index + 1) +
                        " giúp đẩy nội dung xuống sát mép dưới trang 1 để kiểm chứng cắt đoạn qua trang.",
                    CoreLogic::ParagraphFormat::AlignmentType::Left,
                    11.0f,
                    false,
                    0.0f,
                    10.0f
                ) });
            }

            // Đoạn có shading_fill + ParagraphBorders cắt qua 2 trang (widow_orphan_control = true)
            CoreLogic::InputParagraph split_bordered_paragraph;
            split_bordered_paragraph.paragraph_format.shading_fill = "#EFF6FF";
            split_bordered_paragraph.paragraph_format.widow_orphan_control = true;
            split_bordered_paragraph.paragraph_format.space_before_in_points = 6.0f;
            split_bordered_paragraph.paragraph_format.space_after_in_points = 10.0f;
            split_bordered_paragraph.paragraph_format.line_spacing_multiplier = 1.35f;
            split_bordered_paragraph.paragraph_format.borders.top = { true, 1.5f, "#1D4ED8" };
            split_bordered_paragraph.paragraph_format.borders.bottom = { true, 1.5f, "#1D4ED8" };
            split_bordered_paragraph.paragraph_format.borders.left = { true, 1.0f, "#1D4ED8" };
            split_bordered_paragraph.paragraph_format.borders.right = { true, 1.0f, "#1D4ED8" };

            std::string long_bordered_text =
                "Đoạn văn bản có màu nền và đường viền 4 cạnh được thiết kế đủ dài để bị cắt qua ranh giới trang 1 và trang 2. ";
            for (int repeat_index = 0; repeat_index < 12; ++repeat_index) {
                long_bordered_text +=
                    "Dòng kiểm chứng mảnh đầu chỉ vẽ viền trên còn mảnh cuối chỉ vẽ viền dưới (" +
                    std::to_string(repeat_index + 1) + "). ";
            }
            split_bordered_paragraph.text_runs.push_back(make_text_run(long_bordered_text, 11.0f));
            blocks.push_back({ split_bordered_paragraph });

            // Đẩy tiếp xuống gần cuối trang 2 để kiểm tra keep_with_next và keep_lines
            for (int filler_index = 0; filler_index < 19; ++filler_index) {
                blocks.push_back({ make_simple_paragraph(
                    "Đoạn đệm trang 2 số " + std::to_string(filler_index + 1) +
                        " trước cụm tiêu đề giữ liền kề (keep_with_next).",
                    CoreLogic::ParagraphFormat::AlignmentType::Left,
                    11.0f,
                    false,
                    0.0f,
                    10.0f
                ) });
            }

            // Chuỗi nhiều tiêu đề keep_with_next đi cùng đoạn thân bài keep_lines
            for (int heading_index = 1; heading_index <= 3; ++heading_index) {
                CoreLogic::InputParagraph heading = make_simple_paragraph(
                    "TIÊU ĐỀ CHUỖI " + std::to_string(heading_index) + " (keep_with_next = true)",
                    CoreLogic::ParagraphFormat::AlignmentType::Left,
                    12.5f,
                    true,
                    4.0f,
                    4.0f
                );
                heading.paragraph_format.keep_with_next = true;
                blocks.push_back({ heading });
            }

            CoreLogic::InputParagraph kept_body = make_simple_paragraph(
                "Đoạn thân bài đầu tiên ngay sau chuỗi tiêu đề (keep_lines = true): "
                "Cả 3 tiêu đề trên và đoạn thân bài này phải đi cùng nhau sang trang mới thay vì bị tách rời ở cuối trang 2. "
                "Đoạn này có nhiều dòng để xác nhận tính nguyên vẹn khi bật keep_lines.",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.0f,
                false,
                0.0f,
                10.0f
            );
            kept_body.paragraph_format.keep_lines = true;
            blocks.push_back({ kept_body });

            // Kiểm chứng page_break_before
            CoreLogic::InputParagraph break_before_paragraph = make_simple_paragraph(
                "Đoạn này bật page_break_before = true nên bắt buộc phải nhảy sang trang mới.",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.5f,
                true,
                0.0f,
                10.0f
            );
            break_before_paragraph.paragraph_format.page_break_before = true;
            blocks.push_back({ break_before_paragraph });

            // Kiểm chứng page_break_after ở đoạn cuối cùng (không được sinh thêm trang trắng dư)
            CoreLogic::InputParagraph final_break_after = make_simple_paragraph(
                "Đoạn cuối cùng bật page_break_after = true: không được phát sinh trang trắng dư ở cuối tài liệu.",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.0f,
                false,
                0.0f,
                6.0f
            );
            final_break_after.paragraph_format.page_break_after = true;
            blocks.push_back({ final_break_after });

            return scenario;
        }

        // Kịch bản 3: Bảng phức tạp nhiều trang
        VisualScenarioDefinition build_scenario_03_tables_complex_multipage() {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = "03_tables_complex_multipage";
            scenario.scenario_title = "03 - Bảng phức tạp nhiều trang & Gộp ô";
            scenario.scenario_description =
                "Bảng >= 3 trang có lặp hàng tiêu đề (is_header_row), hàng không tách (cannot_split), "
                "hàng dài cắt đồng bộ đa cột, column_span = 2, row_span = 2 & 3, căn dọc Top/Middle/Bottom, "
                "màu nền ô, viền riêng và bảng lồng bảng.";
            scenario.missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup page_setup = make_a4_portrait_page_setup();
            scenario.input_document.page_setup = page_setup;
            scenario.section_page_setups.push_back(page_setup);

            auto& blocks = scenario.input_document.document_blocks;
            blocks.push_back({ make_simple_paragraph(
                "KIỂM THỬ BẢNG BIỂU PHỨC TẠP NHIỀU TRANG",
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                15.0f,
                true,
                0.0f,
                12.0f
            ) });

            CoreLogic::InputTable main_table;
            main_table.grid_column_widths = { 95.0f, 155.0f, 125.0f, 100.0f };
            main_table.has_border_lines = true;
            main_table.border_line_thickness = 0.75f;
            main_table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
            main_table.space_after_in_points = 12.0f;

            // Hàng tiêu đề lặp lại
            CoreLogic::TableRow header_row;
            header_row.is_header_row = true;
            header_row.cannot_split_across_pages = true;
            header_row.table_cells.push_back(make_simple_table_cell("Mã nhóm", 95.0f, "#DBEAFE", CoreLogic::TableCell::VerticalAlignment::Middle, true));
            header_row.table_cells.push_back(make_simple_table_cell("Mô tả chỉ tiêu", 155.0f, "#DBEAFE", CoreLogic::TableCell::VerticalAlignment::Middle, true));
            header_row.table_cells.push_back(make_simple_table_cell("Chi tiết kỹ thuật", 125.0f, "#DBEAFE", CoreLogic::TableCell::VerticalAlignment::Middle, true));
            header_row.table_cells.push_back(make_simple_table_cell("Trạng thái", 100.0f, "#DBEAFE", CoreLogic::TableCell::VerticalAlignment::Middle, true));
            main_table.table_rows.push_back(header_row);

            // Hàng gộp ngang column_span = 2 + bảng lồng bảng
            CoreLogic::TableRow merged_nested_row;
            merged_nested_row.cannot_split_across_pages = true;
            CoreLogic::TableCell span2_cell = make_simple_table_cell(
                "Ô gộp ngang 2 cột (column_span = 2) chứa bảng lồng bên dưới:",
                250.0f,
                "#F8FAFC",
                CoreLogic::TableCell::VerticalAlignment::Top,
                true
            );
            span2_cell.column_span = 2;

            CoreLogic::InputTable nested_table;
            nested_table.grid_column_widths = { 110.0f, 110.0f };
            nested_table.has_border_lines = true;
            nested_table.border_line_thickness = 0.5f;
            nested_table.space_before_in_points = 4.0f;
            CoreLogic::TableRow nested_r0;
            nested_r0.table_cells.push_back(make_simple_table_cell("Bảng con A", 110.0f, "#FEF3C7", CoreLogic::TableCell::VerticalAlignment::Middle, true));
            nested_r0.table_cells.push_back(make_simple_table_cell("Giá trị 100%", 110.0f, "#FEF3C7", CoreLogic::TableCell::VerticalAlignment::Middle));
            CoreLogic::TableRow nested_r1;
            nested_r1.table_cells.push_back(make_simple_table_cell("Bảng con B", 110.0f, "#FFFFFF"));
            nested_r1.table_cells.push_back(make_simple_table_cell("Đạt chuẩn", 110.0f, "#DCFCE7"));
            nested_table.table_rows.push_back(nested_r0);
            nested_table.table_rows.push_back(nested_r1);
            span2_cell.cell_contents.push_back({ nested_table });

            merged_nested_row.table_cells.push_back(span2_cell);
            merged_nested_row.table_cells.push_back(make_simple_table_cell("Căn giữa dọc\n(Middle)", 125.0f, "#F8FAFC", CoreLogic::TableCell::VerticalAlignment::Middle));
            merged_nested_row.table_cells.push_back(make_simple_table_cell("Căn đáy\n(Bottom)", 100.0f, "#F8FAFC", CoreLogic::TableCell::VerticalAlignment::Bottom));
            main_table.table_rows.push_back(merged_nested_row);

            // Cụm row_span = 2
            {
                CoreLogic::TableRow r_start;
                CoreLogic::TableCell span_cell = make_simple_table_cell(
                    "Gộp dọc\nrow_span = 2\n(Middle)",
                    95.0f,
                    "#ECFDF5",
                    CoreLogic::TableCell::VerticalAlignment::Middle,
                    true
                );
                span_cell.row_span = 2;
                r_start.table_cells.push_back(span_cell);
                r_start.table_cells.push_back(make_simple_table_cell("Hàng 1 trong nhóm row_span=2", 155.0f));
                r_start.table_cells.push_back(make_simple_table_cell("Thông số A1", 125.0f));
                r_start.table_cells.push_back(make_simple_table_cell("Top", 100.0f, "", CoreLogic::TableCell::VerticalAlignment::Top));
                main_table.table_rows.push_back(r_start);

                CoreLogic::TableRow r_cont;
                CoreLogic::TableCell cont_placeholder;
                cont_placeholder.width_in_points = 95.0f;
                cont_placeholder.row_span = 0; // Mô phỏng dữ liệu Reader cho ô tiếp nối
                r_cont.table_cells.push_back(cont_placeholder);
                r_cont.table_cells.push_back(make_simple_table_cell("Hàng 2 trong nhóm row_span=2", 155.0f));
                r_cont.table_cells.push_back(make_simple_table_cell("Thông số A2", 125.0f));
                r_cont.table_cells.push_back(make_simple_table_cell("Bottom", 100.0f, "", CoreLogic::TableCell::VerticalAlignment::Bottom));
                main_table.table_rows.push_back(r_cont);
            }

            // Cụm row_span = 3
            {
                for (int sub_row = 0; sub_row < 3; ++sub_row) {
                    CoreLogic::TableRow r_span3;
                    if (sub_row == 0) {
                        CoreLogic::TableCell span_cell = make_simple_table_cell(
                            "Gộp dọc\nrow_span = 3\n(Top)",
                            95.0f,
                            "#EEF2FF",
                            CoreLogic::TableCell::VerticalAlignment::Top,
                            true
                        );
                        span_cell.row_span = 3;
                        r_span3.table_cells.push_back(span_cell);
                    } else {
                        CoreLogic::TableCell placeholder;
                        placeholder.width_in_points = 95.0f;
                        placeholder.row_span = 0;
                        r_span3.table_cells.push_back(placeholder);
                    }
                    r_span3.table_cells.push_back(make_simple_table_cell("Nhóm 3 hàng - Dòng " + std::to_string(sub_row + 1), 155.0f));
                    r_span3.table_cells.push_back(make_simple_table_cell("Kiểm tra đồng bộ viền", 125.0f));
                    r_span3.table_cells.push_back(make_simple_table_cell("OK", 100.0f, "#F0FDF4"));
                    main_table.table_rows.push_back(r_span3);
                }
            }

            // Nhiều hàng cannot_split = true để đẩy qua trang 2
            for (int row_index = 1; row_index <= 14; ++row_index) {
                CoreLogic::TableRow normal_row;
                normal_row.cannot_split_across_pages = true;
                normal_row.table_cells.push_back(make_simple_table_cell("M-" + std::to_string(row_index), 95.0f));
                normal_row.table_cells.push_back(make_simple_table_cell(
                    "Hàng không tách trang số " + std::to_string(row_index) + " có hai dòng nội dung kiểm tra phân trang.",
                    155.0f
                ));
                normal_row.table_cells.push_back(make_simple_table_cell("cannot_split = true", 125.0f));
                normal_row.table_cells.push_back(make_simple_table_cell("Hợp lệ", 100.0f));
                main_table.table_rows.push_back(normal_row);
            }

            // Hàng rất dài cannot_split = false bị cắt đồng bộ đa cột (cột dài >= 10 dòng, cột ngắn 2 dòng)
            {
                CoreLogic::TableRow splittable_row;
                splittable_row.cannot_split_across_pages = false;

                CoreLogic::TableCell short_col = make_simple_table_cell(
                    "Cột ngắn 2 dòng\n(cannot_split=false)",
                    95.0f,
                    "#FFFBEB",
                    CoreLogic::TableCell::VerticalAlignment::Top,
                    true
                );

                CoreLogic::TableCell long_col;
                long_col.width_in_points = 155.0f;
                long_col.padding_left_in_points = 6.0f;
                long_col.padding_right_in_points = 6.0f;
                long_col.padding_top_in_points = 5.0f;
                long_col.padding_bottom_in_points = 5.0f;
                long_col.shading_fill = "#FEF2F2";
                long_col.borders.top = { true, 1.0f, "#991B1B" };
                long_col.borders.bottom = { true, 1.0f, "#991B1B" };
                long_col.borders.left = { true, 1.0f, "#991B1B" };
                long_col.borders.right = { true, 1.0f, "#991B1B" };
                for (int line_num = 1; line_num <= 22; ++line_num) {
                    long_col.cell_contents.push_back({ make_simple_paragraph(
                        "Dòng thứ " + std::to_string(line_num) + " trong cột rất dài bị cắt qua ranh giới trang.",
                        CoreLogic::ParagraphFormat::AlignmentType::Left,
                        10.0f,
                        false,
                        0.0f,
                        3.0f
                    ) });
                }

                CoreLogic::TableCell mid_col = make_simple_table_cell(
                    "Cột 3 bình thường để đối chiếu độ cao đóng khung đồng bộ qua 2 trang.",
                    125.0f,
                    "#FFFBEB"
                );
                CoreLogic::TableCell right_col = make_simple_table_cell("Cột 4", 100.0f, "#FFFBEB");

                splittable_row.table_cells.push_back(short_col);
                splittable_row.table_cells.push_back(long_col);
                splittable_row.table_cells.push_back(mid_col);
                splittable_row.table_cells.push_back(right_col);
                main_table.table_rows.push_back(splittable_row);
            }

            // Thêm các hàng tiếp theo để bảng vượt qua 3 trang rõ ràng
            for (int row_index = 15; row_index <= 26; ++row_index) {
                CoreLogic::TableRow tail_row;
                tail_row.cannot_split_across_pages = true;
                tail_row.table_cells.push_back(make_simple_table_cell("M-" + std::to_string(row_index), 95.0f));
                tail_row.table_cells.push_back(make_simple_table_cell("Hàng phần cuối trang 3 - mục " + std::to_string(row_index), 155.0f));
                tail_row.table_cells.push_back(make_simple_table_cell("Kiểm chứng lặp header", 125.0f));
                tail_row.table_cells.push_back(make_simple_table_cell("Đạt", 100.0f));
                main_table.table_rows.push_back(tail_row);
            }

            blocks.push_back({ main_table });
            return scenario;
        }

        // Kịch bản 4 (hàm dùng chung cho cả 2 chế độ MissingFontPolicy)
        VisualScenarioDefinition build_scenario_04_variant(
            const std::filesystem::path& valid_sample_image_path,
            CoreLogic::MissingFontPolicy missing_font_policy,
            const std::string& scenario_identifier,
            const std::string& scenario_title
        ) {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = scenario_identifier;
            scenario.scenario_title = scenario_title;
            scenario.scenario_description =
                "Kiểm chứng ảnh inline (Left/Center/Right + tự co tỷ lệ), ảnh floating, ảnh mất tệp Fail-Visible, "
                "phông không tồn tại (NonExistentGhostFont_999) và đoạn chứa '\\t' thiếu default_tab_stop.";
            scenario.missing_font_policy = missing_font_policy;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup page_setup = make_a4_portrait_page_setup();
            scenario.input_document.page_setup = page_setup;
            scenario.section_page_setups.push_back(page_setup);

            auto& blocks = scenario.input_document.document_blocks;
            blocks.push_back({ make_simple_paragraph(
                scenario_title,
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                14.0f,
                true,
                0.0f,
                10.0f
            ) });

            // Ảnh inline Left, Center, Right
            const CoreLogic::ParagraphFormat::AlignmentType alignments[3] = {
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                CoreLogic::ParagraphFormat::AlignmentType::Right
            };
            const char* alignment_labels[3] = {
                "Ảnh inline căn trái (96x72 pt):",
                "Ảnh inline căn giữa (96x72 pt):",
                "Ảnh inline căn phải (96x72 pt):"
            };
            for (int index = 0; index < 3; ++index) {
                blocks.push_back({ make_simple_paragraph(alignment_labels[index], CoreLogic::ParagraphFormat::AlignmentType::Left, 10.5f, false, 0.0f, 4.0f) });
                CoreLogic::InputImage inline_image;
                inline_image.image_file_path = valid_sample_image_path.string();
                inline_image.width_in_points = 96.0f;
                inline_image.height_in_points = 72.0f;
                inline_image.image_alignment = alignments[index];
                inline_image.space_after_in_points = 8.0f;
                blocks.push_back({ inline_image });
            }

            // Ảnh quá rộng buộc co tỷ lệ
            blocks.push_back({ make_simple_paragraph("Ảnh quá rộng (900x300 pt) buộc co tỷ lệ theo chiều rộng khả dụng:", CoreLogic::ParagraphFormat::AlignmentType::Left, 10.5f, false, 0.0f, 4.0f) });
            CoreLogic::InputImage oversized_image;
            oversized_image.image_file_path = valid_sample_image_path.string();
            oversized_image.width_in_points = 900.0f;
            oversized_image.height_in_points = 300.0f;
            oversized_image.image_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
            oversized_image.space_after_in_points = 10.0f;
            blocks.push_back({ oversized_image });

            // Ảnh floating không đẩy dòng chảy dọc
            CoreLogic::InputImage floating_image;
            floating_image.image_file_path = valid_sample_image_path.string();
            floating_image.width_in_points = 80.0f;
            floating_image.height_in_points = 60.0f;
            floating_image.is_floating = true;
            floating_image.wrap_type = CoreLogic::InputImage::WrapType::Square;
            floating_image.offset_x_in_points = 360.0f;
            floating_image.offset_y_in_points = 0.0f;
            floating_image.rotation_degrees = 15.0f;
            blocks.push_back({ floating_image });

            CoreLogic::InputParagraph after_floating_paragraph = make_simple_paragraph(
                "Đoạn văn ngay sau ảnh floating (offset_x=360, offset_y=0, xoay 15 độ): "
                "đoạn này không được bị ảnh floating đẩy xuống dòng chảy dọc.",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.0f,
                false,
                0.0f,
                36.0f
            );
            after_floating_paragraph.paragraph_format.indent_right_in_points = 130.0f;
            blocks.push_back({ after_floating_paragraph });

            // Ảnh mất tệp nhưng có kích thước hợp lệ (Fail-Visible)
            blocks.push_back({ make_simple_paragraph(
                "Ảnh mất tệp có kích thước hợp lệ (180x70 pt) — phải chừa trống đúng kích thước và vẽ khung đỏ cảnh báo:",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                10.5f,
                false,
                0.0f,
                4.0f
            ) });
            CoreLogic::InputImage missing_image;
            missing_image.image_file_path = "/nonexistent/visual_harness_missing_file.png";
            missing_image.width_in_points = 180.0f;
            missing_image.height_in_points = 70.0f;
            missing_image.image_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
            missing_image.space_after_in_points = 10.0f;
            blocks.push_back({ missing_image });

            // Phông không tồn tại
            CoreLogic::InputParagraph ghost_font_paragraph;
            ghost_font_paragraph.paragraph_format.space_after_in_points = 8.0f;
            ghost_font_paragraph.text_runs.push_back(make_text_run("Văn bản bình thường trước phông lỗi | ", 11.0f));
            ghost_font_paragraph.text_runs.push_back(make_text_run(
                "Văn bản dùng NonExistentGhostFont_999 (ReserveBlankSpace phải ẩn chữ, giữ khoảng trống)",
                11.0f,
                false,
                false,
                "NonExistentGhostFont_999"
            ));
            blocks.push_back({ ghost_font_paragraph });

            // Đoạn chứa '\t' thiếu default_tab_stop_interval_in_points
            CoreLogic::InputParagraph missing_tab_default_paragraph;
            missing_tab_default_paragraph.paragraph_format.default_tab_stop_interval_in_points = 0.0f;
            missing_tab_default_paragraph.paragraph_format.space_after_in_points = 8.0f;
            missing_tab_default_paragraph.text_runs.push_back(make_text_run("Cột A\tCột B (thiếu default_tab_stop_interval_in_points)", 11.0f));
            blocks.push_back({ missing_tab_default_paragraph });

            return scenario;
        }

        CoreLogic::HeaderFooterPart make_band_part(
            const std::string& relationship_id,
            const std::string& part_name,
            CoreLogic::HeaderFooterReference::ReferenceType reference_type,
            bool is_footer,
            const std::string& line_one_text,
            const std::string& prefix_label
        ) {
            CoreLogic::HeaderFooterPart part;
            part.relationship_id = relationship_id;
            part.part_name = part_name;
            part.reference_type = reference_type;
            part.is_footer = is_footer;

            CoreLogic::InputParagraph line_one = make_simple_paragraph(
                line_one_text,
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                9.5f,
                true,
                0.0f,
                2.0f
            );

            CoreLogic::InputParagraph line_two;
            line_two.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Right;
            line_two.paragraph_format.space_after_in_points = 0.0f;
            line_two.text_runs.push_back(make_text_run(prefix_label + " — Trang ", 9.0f));

            CoreLogic::InputTextRun page_num_run = make_text_run("PAGE", 9.0f, true);
            page_num_run.dynamic_field_type = CoreLogic::DynamicFieldType::PageNumber;
            page_num_run.dynamic_field_instruction = "PAGE";
            line_two.text_runs.push_back(page_num_run);

            line_two.text_runs.push_back(make_text_run("/", 9.0f));

            CoreLogic::InputTextRun total_pages_run = make_text_run("NUMPAGES", 9.0f, true);
            total_pages_run.dynamic_field_type = CoreLogic::DynamicFieldType::TotalPages;
            total_pages_run.dynamic_field_instruction = "NUMPAGES";
            line_two.text_runs.push_back(total_pages_run);

            line_two.text_runs.push_back(make_text_run(" (Section: ", 9.0f));
            CoreLogic::InputTextRun section_pages_run = make_text_run("SECTIONPAGES", 9.0f, true);
            section_pages_run.dynamic_field_type = CoreLogic::DynamicFieldType::SectionPages;
            section_pages_run.dynamic_field_instruction = "SECTIONPAGES";
            line_two.text_runs.push_back(section_pages_run);
            line_two.text_runs.push_back(make_text_run(" trang)", 9.0f));

            part.content.push_back({ line_one });
            part.content.push_back({ line_two });
            return part;
        }

        // Kịch bản 5: Đa section + Header/Footer (First / Even / Default) + Dynamic Fields
        VisualScenarioDefinition build_scenario_05_multisection_headers_footers() {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = "05_multisection_headers_footers";
            scenario.scenario_title = "05 - Đa Section & Header/Footer động";
            scenario.scenario_description =
                "Section 1 khổ dọc (>= 3 trang) dùng đủ 3 khe First/Even/Default cho Header & Footer; "
                "Section 2 chuyển khổ ngang (>= 2 trang) qua InputSectionBreak; kiểm chứng PAGE, NUMPAGES, SECTIONPAGES.";
            scenario.missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup portrait_setup = make_a4_portrait_page_setup();
            CoreLogic::PageSetup landscape_setup = make_a4_landscape_page_setup();
            scenario.input_document.page_setup = portrait_setup;
            scenario.section_page_setups.push_back(portrait_setup);
            scenario.section_page_setups.push_back(landscape_setup);

            auto& parts = scenario.input_document.header_footer_parts;
            parts.push_back(make_band_part("rIdHdrFirst1", "header1.xml", CoreLogic::HeaderFooterReference::ReferenceType::First, false, "HEADER TRANG ĐẦU (FIRST) - SECTION 1 DỌC", "Header First"));
            parts.push_back(make_band_part("rIdHdrEven1", "header2.xml", CoreLogic::HeaderFooterReference::ReferenceType::Even, false, "HEADER TRANG CHẴN (EVEN) - SECTION 1 DỌC", "Header Even"));
            parts.push_back(make_band_part("rIdHdrDef1", "header3.xml", CoreLogic::HeaderFooterReference::ReferenceType::Default, false, "HEADER MẶC ĐỊNH (DEFAULT) - SECTION 1 DỌC", "Header Default"));

            parts.push_back(make_band_part("rIdFtrFirst1", "footer1.xml", CoreLogic::HeaderFooterReference::ReferenceType::First, true, "FOOTER TRANG ĐẦU (FIRST) - SECTION 1 DỌC", "Footer First"));
            parts.push_back(make_band_part("rIdFtrEven1", "footer2.xml", CoreLogic::HeaderFooterReference::ReferenceType::Even, true, "FOOTER TRANG CHẴN (EVEN) - SECTION 1 DỌC", "Footer Even"));
            parts.push_back(make_band_part("rIdFtrDef1", "footer3.xml", CoreLogic::HeaderFooterReference::ReferenceType::Default, true, "FOOTER MẶC ĐỊNH (DEFAULT) - SECTION 1 DỌC", "Footer Default"));

            parts.push_back(make_band_part("rIdHdrDef2", "header4.xml", CoreLogic::HeaderFooterReference::ReferenceType::Default, false, "HEADER KHỔ NGANG (LANDSCAPE) - SECTION 2", "Header S2"));
            parts.push_back(make_band_part("rIdFtrDef2", "footer4.xml", CoreLogic::HeaderFooterReference::ReferenceType::Default, true, "FOOTER KHỔ NGANG (LANDSCAPE) - SECTION 2", "Footer S2"));

            auto& blocks = scenario.input_document.document_blocks;

            // Thân bài có kèm trường động trong thân bài
            CoreLogic::InputParagraph body_dynamic_field_para;
            body_dynamic_field_para.paragraph_format.space_after_in_points = 10.0f;
            body_dynamic_field_para.text_runs.push_back(make_text_run("Trường động trong thân bài: Tổng số trang toàn tài liệu = ", 11.5f, true));
            CoreLogic::InputTextRun body_total_pages = make_text_run("NUMPAGES", 11.5f, true);
            body_total_pages.dynamic_field_type = CoreLogic::DynamicFieldType::TotalPages;
            body_total_pages.dynamic_field_instruction = "NUMPAGES";
            body_dynamic_field_para.text_runs.push_back(body_total_pages);
            body_dynamic_field_para.text_runs.push_back(make_text_run(" trang.", 11.5f, true));
            blocks.push_back({ body_dynamic_field_para });

            // Đủ nội dung để Section 1 có >= 3 trang
            for (int index = 1; index <= 48; ++index) {
                blocks.push_back({ make_simple_paragraph(
                    "Section 1 (Khổ dọc Portrait) — Đoạn nội dung số " + std::to_string(index) +
                        ": kiểm tra chuyển đổi Header/Footer giữa trang 1 (First), trang 2 (Even) và trang 3 (Default).",
                    CoreLogic::ParagraphFormat::AlignmentType::Left,
                    11.0f,
                    false,
                    0.0f,
                    10.0f
                ) });
            }

            CoreLogic::InputSectionBreak section_break_1;
            section_break_1.section_page_setup = portrait_setup;
            section_break_1.header_part_references = {
                { CoreLogic::HeaderFooterReference::ReferenceType::First, "rIdHdrFirst1" },
                { CoreLogic::HeaderFooterReference::ReferenceType::Even, "rIdHdrEven1" },
                { CoreLogic::HeaderFooterReference::ReferenceType::Default, "rIdHdrDef1" }
            };
            section_break_1.footer_part_references = {
                { CoreLogic::HeaderFooterReference::ReferenceType::First, "rIdFtrFirst1" },
                { CoreLogic::HeaderFooterReference::ReferenceType::Even, "rIdFtrEven1" },
                { CoreLogic::HeaderFooterReference::ReferenceType::Default, "rIdFtrDef1" }
            };
            blocks.push_back({ section_break_1 });

            // Section 2: Khổ ngang >= 2 trang
            for (int index = 1; index <= 26; ++index) {
                blocks.push_back({ make_simple_paragraph(
                    "Section 2 (Khổ ngang Landscape) — Đoạn nội dung số " + std::to_string(index) +
                        ": xác nhận kích thước trang xoay ngang 841.89 x 595.28 pt và đánh số trang/sectionpages chính xác.",
                    CoreLogic::ParagraphFormat::AlignmentType::Left,
                    11.0f,
                    false,
                    0.0f,
                    10.0f
                ) });
            }

            CoreLogic::InputSectionBreak section_break_2;
            section_break_2.section_page_setup = landscape_setup;
            section_break_2.header_part_references = {
                { CoreLogic::HeaderFooterReference::ReferenceType::Default, "rIdHdrDef2" }
            };
            section_break_2.footer_part_references = {
                { CoreLogic::HeaderFooterReference::ReferenceType::Default, "rIdFtrDef2" }
            };
            blocks.push_back({ section_break_2 });

            return scenario;
        }

        // Kịch bản 6: Stress & Adversarial
        VisualScenarioDefinition build_scenario_06_stress_and_adversarial() {
            VisualScenarioDefinition scenario;
            scenario.scenario_identifier = "06_stress_and_adversarial";
            scenario.scenario_title = "06 - Ca dị tật & Kiểm thử chịu tải 20-25 trang";
            scenario.scenario_description =
                "Kiểm chứng chốt chặn chống lặp vô hạn khi chiều cao 1 dòng vượt chiều cao trang, "
                "cụm row_span cao hơn cả trang trống, kèm tài liệu dài ~20-25 trang trộn đoạn văn và bảng.";
            scenario.missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            scenario.expect_no_unexpected_critical_errors = true;

            CoreLogic::PageSetup page_setup = make_a4_portrait_page_setup();
            scenario.input_document.page_setup = page_setup;
            scenario.section_page_setups.push_back(page_setup);

            auto& blocks = scenario.input_document.document_blocks;
            blocks.push_back({ make_simple_paragraph(
                "KIỂM THỬ CA DỊ TẬT VÀ TÀI LIỆU DÀI 20-25 TRANG",
                CoreLogic::ParagraphFormat::AlignmentType::Center,
                15.0f,
                true,
                0.0f,
                10.0f
            ) });

            // Ca dị tật 1: đoạn đơn có line_spacing Exact vượt quá vùng nội dung trang (697.89 pt)
            CoreLogic::InputParagraph oversized_line_paragraph = make_simple_paragraph(
                "Ca dị tật 1: Đoạn văn này cấu hình line_spacing_rule = Exact với chiều cao 1 dòng = 760pt (> chiều cao vùng trang 697.89pt).",
                CoreLogic::ParagraphFormat::AlignmentType::Left,
                11.0f,
                false,
                0.0f,
                8.0f
            );
            oversized_line_paragraph.paragraph_format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Exact;
            oversized_line_paragraph.paragraph_format.line_spacing_in_points = 760.0f;
            blocks.push_back({ oversized_line_paragraph });

            // Ca dị tật 2: cụm row_span = 2 cao hơn 1 trang trống
            {
                CoreLogic::InputTable giant_span_table;
                giant_span_table.grid_column_widths = { 160.0f, 315.0f };
                giant_span_table.has_border_lines = true;
                giant_span_table.border_line_thickness = 0.75f;
                giant_span_table.space_after_in_points = 10.0f;

                CoreLogic::TableRow row0;
                row0.height_in_points = 420.0f;
                row0.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
                CoreLogic::TableCell span_cell = make_simple_table_cell(
                    "Cụm row_span = 2 có tổng chiều cao tối thiểu > 800pt (lớn hơn 1 trang trống).",
                    160.0f,
                    "#FEF2F2",
                    CoreLogic::TableCell::VerticalAlignment::Top,
                    true
                );
                span_cell.row_span = 2;
                row0.table_cells.push_back(span_cell);
                row0.table_cells.push_back(make_simple_table_cell("Phần 1 cụm row_span quá khổ (420pt).", 315.0f));

                CoreLogic::TableRow row1;
                row1.height_in_points = 420.0f;
                row1.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
                CoreLogic::TableCell placeholder;
                placeholder.width_in_points = 160.0f;
                placeholder.row_span = 0;
                row1.table_cells.push_back(placeholder);
                row1.table_cells.push_back(make_simple_table_cell("Phần 2 cụm row_span quá khổ (420pt).", 315.0f));

                giant_span_table.table_rows.push_back(row0);
                giant_span_table.table_rows.push_back(row1);
                blocks.push_back({ giant_span_table });
            }

            // Tài liệu dài ~20-25 trang trộn lẫn đoạn văn và bảng biểu
            for (int section_batch = 1; section_batch <= 30; ++section_batch) {
                for (int para_index = 1; para_index <= 6; ++para_index) {
                    blocks.push_back({ make_simple_paragraph(
                        "Nhóm " + std::to_string(section_batch) + " — Đoạn " + std::to_string(para_index) +
                            ": Đoạn văn bản kiểm thử chịu tải độ ổn định tọa độ trên nhiều trang liên tiếp, "
                            "đảm bảo tốc độ đo phông HarfBuzz và cắt mảnh phân trang giữ nguyên tính nhất quán.",
                        CoreLogic::ParagraphFormat::AlignmentType::Justify,
                        10.5f,
                        false,
                        0.0f,
                        6.0f
                    ) });
                }

                CoreLogic::InputTable batch_table;
                batch_table.grid_column_widths = { 80.0f, 250.0f, 145.0f };
                batch_table.has_border_lines = true;
                batch_table.border_line_thickness = 0.5f;
                batch_table.space_after_in_points = 8.0f;

                for (int table_row_idx = 1; table_row_idx <= 4; ++table_row_idx) {
                    CoreLogic::TableRow row;
                    row.cannot_split_across_pages = true;
                    row.table_cells.push_back(make_simple_table_cell(
                        std::to_string(section_batch) + "." + std::to_string(table_row_idx),
                        80.0f
                    ));
                    row.table_cells.push_back(make_simple_table_cell(
                        "Dữ liệu kiểm thử chịu tải bảng biểu đợt " + std::to_string(section_batch),
                        250.0f
                    ));
                    row.table_cells.push_back(make_simple_table_cell("OK", 145.0f, "#F0FDF4"));
                    batch_table.table_rows.push_back(row);
                }
                blocks.push_back({ batch_table });
            }

            return scenario;
        }

    } // namespace

    bool generate_valid_sample_png_file(const std::filesystem::path& output_png_path) {
        try {
            if (output_png_path.has_parent_path()) {
                std::filesystem::create_directories(output_png_path.parent_path());
            }

            constexpr std::uint32_t IMAGE_WIDTH = 64U;
            constexpr std::uint32_t IMAGE_HEIGHT = 48U;

            std::vector<unsigned char> raw_scanlines;
            raw_scanlines.reserve(IMAGE_HEIGHT * (1U + IMAGE_WIDTH * 3U));

            for (std::uint32_t y = 0; y < IMAGE_HEIGHT; ++y) {
                raw_scanlines.push_back(0x00); // Filter type 0 (None)
                for (std::uint32_t x = 0; x < IMAGE_WIDTH; ++x) {
                    const bool is_border =
                        (x < 3U || x >= IMAGE_WIDTH - 3U || y < 3U || y >= IMAGE_HEIGHT - 3U);
                    const bool is_diagonal = (x == y || (x + y == IMAGE_WIDTH - 1U));
                    if (is_border) {
                        raw_scanlines.push_back(30);
                        raw_scanlines.push_back(64);
                        raw_scanlines.push_back(175);
                    } else if (is_diagonal) {
                        raw_scanlines.push_back(245);
                        raw_scanlines.push_back(158);
                        raw_scanlines.push_back(11);
                    } else {
                        raw_scanlines.push_back(186);
                        raw_scanlines.push_back(230);
                        raw_scanlines.push_back(253);
                    }
                }
            }

            std::vector<unsigned char> zlib_stream;
            zlib_stream.reserve(raw_scanlines.size() + 11U);
            zlib_stream.push_back(0x78); // CMF: Deflate, 32K window
            zlib_stream.push_back(0x01); // FLG: FCHECK valid for 0x7801

            const std::uint16_t block_length = static_cast<std::uint16_t>(raw_scanlines.size());
            const std::uint16_t inverted_length = static_cast<std::uint16_t>(~block_length);
            zlib_stream.push_back(0x01); // BFINAL=1, BTYPE=00 (stored)
            zlib_stream.push_back(static_cast<unsigned char>(block_length & 0xFF));
            zlib_stream.push_back(static_cast<unsigned char>((block_length >> 8) & 0xFF));
            zlib_stream.push_back(static_cast<unsigned char>(inverted_length & 0xFF));
            zlib_stream.push_back(static_cast<unsigned char>((inverted_length >> 8) & 0xFF));
            zlib_stream.insert(zlib_stream.end(), raw_scanlines.begin(), raw_scanlines.end());
            append_uint32_big_endian(zlib_stream, calculate_adler32(raw_scanlines));

            std::vector<unsigned char> png_bytes = {
                0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A
            };

            std::vector<unsigned char> ihdr_data;
            append_uint32_big_endian(ihdr_data, IMAGE_WIDTH);
            append_uint32_big_endian(ihdr_data, IMAGE_HEIGHT);
            ihdr_data.push_back(8); // bit depth
            ihdr_data.push_back(2); // RGB
            ihdr_data.push_back(0); // compression
            ihdr_data.push_back(0); // filter
            ihdr_data.push_back(0); // interlace
            append_png_chunk(png_bytes, "IHDR", ihdr_data);
            append_png_chunk(png_bytes, "IDAT", zlib_stream);
            append_png_chunk(png_bytes, "IEND", {});

            std::ofstream output_stream(output_png_path, std::ios::binary | std::ios::trunc);
            if (!output_stream.is_open()) {
                return false;
            }
            output_stream.write(
                reinterpret_cast<const char*>(png_bytes.data()),
                static_cast<std::streamsize>(png_bytes.size())
            );
            output_stream.flush();
            return output_stream.good();
        } catch (...) {
            return false;
        }
    }

    std::vector<VisualScenarioDefinition> build_all_visual_harness_scenarios(
        const std::filesystem::path& valid_sample_image_path
    ) {
        std::vector<VisualScenarioDefinition> scenarios;
        scenarios.push_back(build_scenario_01_typography_and_vietnamese());
        scenarios.push_back(build_scenario_02_tabs_and_pagination_rules());
        scenarios.push_back(build_scenario_03_tables_complex_multipage());
        scenarios.push_back(build_scenario_04_variant(
            valid_sample_image_path,
            CoreLogic::MissingFontPolicy::SubstituteWithWarning,
            "04_images_and_fail_visible_errors",
            "04 - Hình ảnh, Fail-Visible & Thay thế phông (SubstituteWithWarning)"
        ));
        scenarios.push_back(build_scenario_04_variant(
            valid_sample_image_path,
            CoreLogic::MissingFontPolicy::ReserveBlankSpace,
            "04_images_and_fail_visible_errors_reserve_blank",
            "04b - Hình ảnh, Fail-Visible & Chừa khoảng trống (ReserveBlankSpace)"
        ));
        scenarios.push_back(build_scenario_05_multisection_headers_footers());
        scenarios.push_back(build_scenario_06_stress_and_adversarial());
        return scenarios;
    }

} // namespace VisualHarness
