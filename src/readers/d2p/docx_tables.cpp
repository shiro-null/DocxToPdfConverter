#include <pugixml.hpp>
#include <string>
#include <vector>
#include <algorithm>
#include <map>
#include <filesystem>

#include "docx_internal.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

    namespace {

        void parseTableBorderNode(const pugi::xml_node border_node, TableBorderEdge& border) {
            if (!border_node) {
                return;
            }

            std::string border_val = border_node.attribute("w:val").as_string();
            if (border_val.empty() || border_val == "none" || border_val == "nil") {
                return;
            }

            border.has_border = true;
            int sz_val = border_node.attribute("w:sz").as_int();
            if (sz_val > 0) {
                border.thickness_in_points = sz_val / 8.0f;
            }
            std::string color_val = border_node.attribute("w:color").as_string();
            if (!color_val.empty() && color_val != "auto") {
                border.color = color_val[0] == '#' ? color_val : "#" + color_val;
            }
        }

        void parseBorderGroup(const pugi::xml_node border_group_node, TableBorders& borders) {
            if (!border_group_node) {
                return;
            }

            parseTableBorderNode(border_group_node.child("w:top"), borders.top);
            parseTableBorderNode(border_group_node.child("w:bottom"), borders.bottom);
            parseTableBorderNode(border_group_node.child("w:left"), borders.left);
            parseTableBorderNode(border_group_node.child("w:right"), borders.right);
        }

        float getCellWidth(pugi::xml_node tc_node) {
            pugi::xml_node tcPr = tc_node.child("w:tcPr");
            if (tcPr) {
                pugi::xml_node tcW = tcPr.child("w:tcW");
                if (tcW) {
                    int w_val = tcW.attribute("w:w").as_int();
                    if (w_val > 0) {
                        return w_val / 20.0f;
                    }
                }
            }
            return 0.0f;
        }

        // Lề đệm mặc định của ô bảng (tính theo twips; -1 = không chỉ định).
        // Lấy từ w:tblPr/w:tblCellMar, ô nào có w:tcPr/w:tcMar sẽ ghi đè.
        struct TableCellMargins {
            int left_twips = -1;
            int right_twips = -1;
            int top_twips = -1;
            int bottom_twips = -1;
        };

        // Đọc lề đệm cho một ô: ưu tiên w:tcPr/w:tcMar, kế đến w:tblCellMar.
        // Cạnh nào không được chỉ định ở cả hai nơi thì giữ nguyên mặc định của model.
        void parseCellMargins(pugi::xml_node tcPr_node, const TableCellMargins& table_default_margins, TableCell& cell) {
            if (!tcPr_node) return;

            int left_twips = table_default_margins.left_twips;
            int right_twips = table_default_margins.right_twips;
            int top_twips = table_default_margins.top_twips;
            int bottom_twips = table_default_margins.bottom_twips;

            pugi::xml_node tc_mar_node = tcPr_node.child("w:tcMar");
            if (tc_mar_node) {
                pugi::xml_node mar_side_node = tc_mar_node.child("w:left");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    left_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:right");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    right_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:top");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    top_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:bottom");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    bottom_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
            }

            if (left_twips >= 0) cell.padding_left_in_points = left_twips / 20.0f;
            if (right_twips >= 0) cell.padding_right_in_points = right_twips / 20.0f;
            if (top_twips >= 0) cell.padding_top_in_points = top_twips / 20.0f;
            if (bottom_twips >= 0) cell.padding_bottom_in_points = bottom_twips / 20.0f;
        }

        // Đọc thuộc tính cấp bảng từ w:tblPr: căn lề (w:jc), thụt lề (w:tblInd),
        // khung viền (w:tblBorders) và lề đệm mặc định (w:tblCellMar).
        void parseTableProperties(pugi::xml_node tbl_node, InputTable& table, TableCellMargins& default_margins) {
            pugi::xml_node tblPr = tbl_node.child("w:tblPr");
            if (!tblPr) return;

            pugi::xml_node jc_node = tblPr.child("w:jc");
            if (jc_node) {
                std::string val = jc_node.attribute("w:val").as_string();
                if (val == "center") {
                    table.table_alignment = ParagraphFormat::AlignmentType::Center;
                } else if (val == "right" || val == "end") {
                    table.table_alignment = ParagraphFormat::AlignmentType::Right;
                } else {
                    table.table_alignment = ParagraphFormat::AlignmentType::Left;
                }
            }

            pugi::xml_node tbl_ind_node = tblPr.child("w:tblInd");
            if (tbl_ind_node && tbl_ind_node.attribute("w:w")) {
                table.table_indent_in_points = tbl_ind_node.attribute("w:w").as_int() / 20.0f;
            }

            pugi::xml_node tbl_style_node = tblPr.child("w:tblStyle");
            if (tbl_style_node) {
                table.table_style_id = tbl_style_node.attribute("w:val").as_string();
            }

            pugi::xml_node tbl_layout_node = tblPr.child("w:tblLayout");
            if (tbl_layout_node) {
                std::string layout_type = tbl_layout_node.attribute("w:type").as_string();
                if (layout_type == "autofit") {
                    table.layout_type = InputTable::LayoutType::Autofit;
                }
            }

            pugi::xml_node tbl_grid_node = tbl_node.child("w:tblGrid");
            if (tbl_grid_node) {
                for (pugi::xml_node grid_col_node = tbl_grid_node.child("w:gridCol");
                     grid_col_node; grid_col_node = grid_col_node.next_sibling("w:gridCol")) {
                    int width_twips = grid_col_node.attribute("w:w").as_int();
                    if (width_twips > 0) {
                        table.grid_column_widths.push_back(width_twips / 20.0f);
                    }
                }
            }

            pugi::xml_node tbl_borders_node = tblPr.child("w:tblBorders");
            if (tbl_borders_node) {
                parseBorderGroup(tbl_borders_node, table.borders);
                bool has_any_border = false;
                float maximum_border_thickness = table.border_line_thickness;
                for (pugi::xml_node side_node = tbl_borders_node.first_child();
                     side_node; side_node = side_node.next_sibling()) {
                    std::string border_val = side_node.attribute("w:val").as_string();
                    if (border_val.empty() || border_val == "none" || border_val == "nil") {
                        continue;
                    }
                    has_any_border = true;
                    int sz_val = side_node.attribute("w:sz").as_int();
                    if (sz_val > 0) {
                        maximum_border_thickness = std::max(maximum_border_thickness, sz_val / 8.0f);
                    }
                }
                table.has_border_lines = has_any_border;
                table.border_line_thickness = maximum_border_thickness;
            }

            pugi::xml_node tbl_cell_spacing_node = tblPr.child("w:tblCellSpacing");
            if (tbl_cell_spacing_node && tbl_cell_spacing_node.attribute("w:w")) {
                table.cell_spacing = tbl_cell_spacing_node.attribute("w:w").as_int() / 20.0f;
            }

            pugi::xml_node tbl_cell_mar_node = tblPr.child("w:tblCellMar");
            if (tbl_cell_mar_node) {
                pugi::xml_node mar_side_node = tbl_cell_mar_node.child("w:left");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.left_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:right");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.right_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:top");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.top_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:bottom");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.bottom_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
            }
        }

        void parseRowProperties(pugi::xml_node trPr, TableRow& row) {
            if (!trPr) {
                return;
            }

            pugi::xml_node tr_height_node = trPr.child("w:trHeight");
            if (tr_height_node) {
                row.height_in_points = tr_height_node.attribute("w:val").as_int() / 20.0f;
                std::string height_rule = tr_height_node.attribute("w:hRule").as_string();
                if (height_rule == "atLeast") {
                    row.height_rule = TableRow::HeightRule::AtLeast;
                } else if (height_rule == "exact") {
                    row.height_rule = TableRow::HeightRule::Exact;
                } else {
                    row.height_rule = TableRow::HeightRule::Auto;
                }
            }

            if (trPr.child("w:tblHeader")) {
                row.is_header_row = true;
            }
        }

        void parseCellProperties(pugi::xml_node tcPr, TableCell& cell) {
            if (!tcPr) {
                return;
            }

            pugi::xml_node v_align_node = tcPr.child("w:vAlign");
            if (v_align_node) {
                std::string align_val = v_align_node.attribute("w:val").as_string();
                if (align_val == "center") {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Middle;
                } else if (align_val == "bottom") {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Bottom;
                } else {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Top;
                }
            }

            pugi::xml_node shading_node = tcPr.child("w:shd");
            if (shading_node) {
                std::string shading_fill = shading_node.attribute("w:fill").as_string();
                if (!shading_fill.empty()) {
                    cell.shading_fill = shading_fill;
                }
            }

            pugi::xml_node tc_borders_node = tcPr.child("w:tcBorders");
            if (tc_borders_node) {
                parseBorderGroup(tc_borders_node, cell.borders);
            }

            pugi::xml_node tc_w_node = tcPr.child("w:tcW");
            if (tc_w_node) {
                std::string width_type = tc_w_node.attribute("w:type").as_string();
                if (width_type == "pct") {
                    cell.width_percent = tc_w_node.attribute("w:w").as_float();
                }
            }
        }

    } // Kết thúc không gian tên ẩn

    void parseCellContent(pugi::xml_node tc_node, std::vector<DocumentBlock>& cell_contents,
                          const NumberingDefinition& numbering_definition,
                          ListNumberingCounters& list_counters,
                          const StylesDefinition& styles_definition,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& word_directory) {
        for (pugi::xml_node child = tc_node.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();

            if (name == "w:p") {
                InputParagraph para;
                std::string paragraph_style_id;
                pugi::xml_node p_style_node = child.child("w:pPr").child("w:pStyle");
                if (p_style_node) {
                    paragraph_style_id = p_style_node.attribute("w:val").as_string();
                }
                styles_definition.applyParagraphStyleBase(para.paragraph_format, paragraph_style_id);
                extractParagraphProperties(child, para);
                applyParagraphNumbering(child, para, numbering_definition, list_counters);

                InputTextRun style_base_run;
                styles_definition.applyRunDefaults(style_base_run, paragraph_style_id);

                ParagraphExtraction extraction;
                extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                     image_relationships, package_root_directory, word_directory);
                para.text_runs = std::move(extraction.text_runs);
                para.paragraph_format.page_break_after = extraction.contains_page_break;

                if (!para.text_runs.empty()) {
                    DocumentBlock block;
                    block.block_element = para;
                    cell_contents.push_back(block);
                }
                for (const InputImage& image : extraction.images) {
                    DocumentBlock image_block;
                    image_block.block_element = image;
                    cell_contents.push_back(image_block);
                }
            }
            else if (name == "w:tbl") {
                InputTable nested_table = parseTable(child, numbering_definition, list_counters, styles_definition,
                                                     image_relationships, package_root_directory, word_directory);

                DocumentBlock block;
                block.block_element = nested_table;
                cell_contents.push_back(block);
            }
        }
    }

    InputTable parseTable(pugi::xml_node tbl_node,
                          const NumberingDefinition& numbering_definition,
                          ListNumberingCounters& list_counters,
                          const StylesDefinition& styles_definition,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& word_directory) {
        InputTable table;
        TableCellMargins table_default_margins;
        parseTableProperties(tbl_node, table, table_default_margins);

        // Lưu thông tin hỗ trợ (chỉ mục cột lưới, trạng thái vMerge) để
        // tính row_span sau khi đã duyệt toàn bộ các hàng (hai lượt).
        struct RowBuildData {
            TableRow row;
            std::vector<int> grid_column_indices;
            std::vector<int> vmerge_states; // 0 = không gộp, 1 = restart, 2 = continue
        };
        std::vector<RowBuildData> built_rows;

        // LƯỢT 1: Duyệt các hàng và ô, đọc width, gridSpan, vMerge, tcMar
        for (pugi::xml_node tr_node = tbl_node.child("w:tr"); tr_node; tr_node = tr_node.next_sibling("w:tr")) {
            RowBuildData row_data;
            int grid_column_index = 0;
            parseRowProperties(tr_node.child("w:trPr"), row_data.row);

            for (pugi::xml_node tc_node = tr_node.child("w:tc"); tc_node; tc_node = tc_node.next_sibling("w:tc")) {
                TableCell cell;
                pugi::xml_node tcPr = tc_node.child("w:tcPr");

                cell.width_in_points = getCellWidth(tc_node);

                // Gộp ngang: w:gridSpan (số cột lưới mà ô trải rộng)
                int grid_span = 1;
                pugi::xml_node grid_span_node = tcPr.child("w:gridSpan");
                if (grid_span_node && grid_span_node.attribute("w:val")) {
                    grid_span = std::max(1, grid_span_node.attribute("w:val").as_int(1));
                }
                cell.column_span = grid_span;

                // Gộp dọc: w:vMerge (restart đánh dấu ô bắt đầu, continue là ô nối tiếp)
                int vmerge_state = 0;
                pugi::xml_node v_merge_node = tcPr.child("w:vMerge");
                if (v_merge_node) {
                    std::string v_merge_val = v_merge_node.attribute("w:val").as_string();
                    vmerge_state = (v_merge_val == "restart") ? 1 : 2;
                }

                parseCellMargins(tcPr, table_default_margins, cell);
                parseCellProperties(tcPr, cell);
                parseCellContent(tc_node, cell.cell_contents, numbering_definition, list_counters, styles_definition,
                                 image_relationships, package_root_directory, word_directory);

                row_data.row.table_cells.push_back(cell);
                row_data.grid_column_indices.push_back(grid_column_index);
                row_data.vmerge_states.push_back(vmerge_state);
                grid_column_index += grid_span;
            }
            built_rows.push_back(std::move(row_data));
        }

        // LƯỢT 2: Tính row_span cho các ô vMerge dựa trên các hàng phía sau
        for (std::size_t row_index = 0; row_index < built_rows.size(); ++row_index) {
            RowBuildData& current_row = built_rows[row_index];
            for (std::size_t cell_index = 0; cell_index < current_row.row.table_cells.size(); ++cell_index) {
                if (current_row.vmerge_states[cell_index] == 2) {
                    // Ô nối tiếp (continue): không hiển thị nội dung riêng
                    current_row.row.table_cells[cell_index].row_span = 0;
                    continue;
                }
                if (current_row.vmerge_states[cell_index] != 1) {
                    continue;
                }

                int target_grid_column = current_row.grid_column_indices[cell_index];
                int span_count = 1;
                for (std::size_t next_row_index = row_index + 1; next_row_index < built_rows.size(); ++next_row_index) {
                    const RowBuildData& next_row = built_rows[next_row_index];
                    bool found_continuation = false;
                    for (std::size_t next_cell_index = 0; next_cell_index < next_row.row.table_cells.size(); ++next_cell_index) {
                        if (next_row.grid_column_indices[next_cell_index] == target_grid_column) {
                            found_continuation = (next_row.vmerge_states[next_cell_index] == 2);
                            break;
                        }
                    }
                    if (found_continuation) {
                        ++span_count;
                    } else {
                        break;
                    }
                }
                current_row.row.table_cells[cell_index].row_span = span_count;
            }
        }

        for (RowBuildData& row_data : built_rows) {
            table.table_rows.push_back(std::move(row_data.row));
        }

        return table;
    }

} // namespace internal
} // namespace DocumentReaders
