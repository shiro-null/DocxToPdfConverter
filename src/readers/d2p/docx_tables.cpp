#include "readers/d2p/docx_tables.h"
#include "readers/d2p/docx_sections.h" // parseNodeIntoBlocks
#include <algorithm>

namespace DocumentReaders {
namespace internal {

namespace {
    void parseTableBorderNode(const pugi::xml_node border_node, CoreLogic::TableBorderEdge& border) {
        if (!border_node) return;
        std::string border_value = border_node.attribute("w:val").as_string();
        if (border_value.empty() || border_value == "none" || border_value == "nil") return;
        border.has_border = true;
        int size_value = border_node.attribute("w:sz").as_int();
        if (size_value > 0) border.thickness_in_points = size_value / 8.0f;
        std::string color_value = border_node.attribute("w:color").as_string();
        if (!color_value.empty() && color_value != "auto")
            border.color = color_value[0] == '#' ? color_value : "#" + color_value;
    }

    void parseBorderGroup(const pugi::xml_node border_group_node, CoreLogic::TableBorders& borders) {
        if (!border_group_node) return;
        parseTableBorderNode(border_group_node.child("w:top"), borders.top);
        parseTableBorderNode(border_group_node.child("w:bottom"), borders.bottom);
        parseTableBorderNode(border_group_node.child("w:left"), borders.left);
        parseTableBorderNode(border_group_node.child("w:right"), borders.right);
    }

    float getCellWidth(pugi::xml_node cell_node) {
        pugi::xml_node cell_properties = cell_node.child("w:tcPr");
        if (cell_properties) {
            pugi::xml_node cell_width_node = cell_properties.child("w:tcW");
            if (cell_width_node) {
                int width_value = cell_width_node.attribute("w:w").as_int();
                if (width_value > 0) return width_value / 20.0f;
            }
        }
        return 0.0f;
    }

    struct TableCellMargins {
        int left_twips = -1;
        int right_twips = -1;
        int top_twips = -1;
        int bottom_twips = -1;
    };

    void parseCellMargins(pugi::xml_node cell_properties_node, const TableCellMargins& table_default_margins, CoreLogic::TableCell& cell) {
        if (!cell_properties_node) return;
        int left_twips = table_default_margins.left_twips;
        int right_twips = table_default_margins.right_twips;
        int top_twips = table_default_margins.top_twips;
        int bottom_twips = table_default_margins.bottom_twips;

        pugi::xml_node cell_margins_node = cell_properties_node.child("w:tcMar");
        if (cell_margins_node) {
            pugi::xml_node side_node = cell_margins_node.child("w:left");
            if (side_node && side_node.attribute("w:w"))
                left_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:right");
            if (side_node && side_node.attribute("w:w"))
                right_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:top");
            if (side_node && side_node.attribute("w:w"))
                top_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:bottom");
            if (side_node && side_node.attribute("w:w"))
                bottom_twips = side_node.attribute("w:w").as_int(-1);
        }

        if (left_twips >= 0) cell.padding_left_in_points = left_twips / 20.0f;
        if (right_twips >= 0) cell.padding_right_in_points = right_twips / 20.0f;
        if (top_twips >= 0) cell.padding_top_in_points = top_twips / 20.0f;
        if (bottom_twips >= 0) cell.padding_bottom_in_points = bottom_twips / 20.0f;
    }

    void parseTableProperties(pugi::xml_node table_node, CoreLogic::InputTable& table, TableCellMargins& default_margins) {
        pugi::xml_node table_properties = table_node.child("w:tblPr");
        if (!table_properties) return;

        pugi::xml_node justification_node = table_properties.child("w:jc");
        if (justification_node) {
            std::string value = justification_node.attribute("w:val").as_string();
            if (value == "center") table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
            else if (value == "right" || value == "end") table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Right;
            else table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Left;
        }

        pugi::xml_node indent_node = table_properties.child("w:tblInd");
        if (indent_node && indent_node.attribute("w:w"))
            table.table_indent_in_points = indent_node.attribute("w:w").as_int() / 20.0f;

        pugi::xml_node style_node = table_properties.child("w:tblStyle");
        if (style_node) table.table_style_id = style_node.attribute("w:val").as_string();

        pugi::xml_node layout_node = table_properties.child("w:tblLayout");
        if (layout_node) {
            std::string layout_type = layout_node.attribute("w:type").as_string();
            if (layout_type == "autofit") table.layout_type = CoreLogic::InputTable::LayoutType::Autofit;
        }

        pugi::xml_node grid_node = table_node.child("w:tblGrid");
        if (grid_node) {
            for (pugi::xml_node grid_col_node = grid_node.child("w:gridCol");
                 grid_col_node; grid_col_node = grid_col_node.next_sibling("w:gridCol")) {
                int width_twips = grid_col_node.attribute("w:w").as_int();
                if (width_twips > 0) table.grid_column_widths.push_back(width_twips / 20.0f);
            }
        }

        pugi::xml_node borders_node = table_properties.child("w:tblBorders");
        if (borders_node) {
            parseBorderGroup(borders_node, table.borders);
            bool has_any_border = false;
            float max_border_thickness = table.border_line_thickness;
            for (pugi::xml_node side_node = borders_node.first_child();
                 side_node; side_node = side_node.next_sibling()) {
                std::string border_value = side_node.attribute("w:val").as_string();
                if (border_value.empty() || border_value == "none" || border_value == "nil") continue;
                has_any_border = true;
                int size_value = side_node.attribute("w:sz").as_int();
                if (size_value > 0) max_border_thickness = std::max(max_border_thickness, size_value / 8.0f);
            }
            table.has_border_lines = has_any_border;
            table.border_line_thickness = max_border_thickness;
        }

        pugi::xml_node cell_spacing_node = table_properties.child("w:tblCellSpacing");
        if (cell_spacing_node && cell_spacing_node.attribute("w:w"))
            table.cell_spacing = cell_spacing_node.attribute("w:w").as_int() / 20.0f;

        pugi::xml_node cell_margins_node = table_properties.child("w:tblCellMar");
        if (cell_margins_node) {
            pugi::xml_node side_node = cell_margins_node.child("w:left");
            if (side_node && side_node.attribute("w:w"))
                default_margins.left_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:right");
            if (side_node && side_node.attribute("w:w"))
                default_margins.right_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:top");
            if (side_node && side_node.attribute("w:w"))
                default_margins.top_twips = side_node.attribute("w:w").as_int(-1);
            side_node = cell_margins_node.child("w:bottom");
            if (side_node && side_node.attribute("w:w"))
                default_margins.bottom_twips = side_node.attribute("w:w").as_int(-1);
        }
    }

    void parseRowProperties(pugi::xml_node row_properties_node, CoreLogic::TableRow& row) {
        if (!row_properties_node) return;
        pugi::xml_node row_height_node = row_properties_node.child("w:trHeight");
        if (row_height_node) {
            row.height_in_points = row_height_node.attribute("w:val").as_int() / 20.0f;
            std::string height_rule = row_height_node.attribute("w:hRule").as_string();
            if (height_rule == "atLeast") row.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
            else if (height_rule == "exact") row.height_rule = CoreLogic::TableRow::HeightRule::Exact;
            else row.height_rule = CoreLogic::TableRow::HeightRule::Auto;
        }
        if (row_properties_node.child("w:tblHeader")) row.is_header_row = true;
    }

    void parseCellProperties(pugi::xml_node cell_properties_node, CoreLogic::TableCell& cell) {
        if (!cell_properties_node) return;
        pugi::xml_node vertical_alignment_node = cell_properties_node.child("w:vAlign");
        if (vertical_alignment_node) {
            std::string alignment_value = vertical_alignment_node.attribute("w:val").as_string();
            if (alignment_value == "center") cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Middle;
            else if (alignment_value == "bottom") cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Bottom;
            else cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Top;
        }
        pugi::xml_node shading_node = cell_properties_node.child("w:shd");
        if (shading_node) {
            std::string shading_fill = shading_node.attribute("w:fill").as_string();
            if (!shading_fill.empty()) cell.shading_fill = shading_fill;
        }
        pugi::xml_node borders_node = cell_properties_node.child("w:tcBorders");
        if (borders_node) parseBorderGroup(borders_node, cell.borders);
        pugi::xml_node cell_width_node = cell_properties_node.child("w:tcW");
        if (cell_width_node) {
            std::string width_type = cell_width_node.attribute("w:type").as_string();
            if (width_type == "pct") cell.width_percent = cell_width_node.attribute("w:w").as_float();
        }
    }
} // anonymous namespace

// ============================================================
// parseCellContent (sử dụng parseNodeIntoBlocks)
// ============================================================
void parseCellContent(pugi::xml_node cell_node, std::vector<CoreLogic::DocumentBlock>& cell_contents,
                      const NumberingDefinition& numbering_definition,
                      ListNumberingCounters& list_counters,
                      const StylesDefinition& styles_definition,
                      const std::map<std::string, std::string>& image_relationships,
                      const std::filesystem::path& package_root_directory,
                      const std::filesystem::path& content_directory) {
    // Sử dụng parseNodeIntoBlocks để xử lý nội dung ô
    parseNodeIntoBlocks(cell_node, cell_contents, numbering_definition, list_counters,
                        styles_definition, image_relationships,
                        package_root_directory, content_directory, "table_cell");
}

// ============================================================
// parseTable
// ============================================================
CoreLogic::InputTable parseTable(pugi::xml_node table_node,
                                 const NumberingDefinition& numbering_definition,
                                 ListNumberingCounters& list_counters,
                                 const StylesDefinition& styles_definition,
                                 const std::map<std::string, std::string>& image_relationships,
                                 const std::filesystem::path& package_root_directory,
                                 const std::filesystem::path& content_directory) {
    CoreLogic::InputTable table;
    TableCellMargins table_default_margins;
    parseTableProperties(table_node, table, table_default_margins);

    struct RowBuildData {
        CoreLogic::TableRow row;
        std::vector<int> grid_column_indices;
        std::vector<int> vertical_merge_states; // 0: none, 1: restart, 2: continue
    };
    std::vector<RowBuildData> built_rows;

    // First pass: collect rows, cells, gridSpan, vMerge
    for (pugi::xml_node row_node = table_node.child("w:tr"); row_node; row_node = row_node.next_sibling("w:tr")) {
        RowBuildData row_data;
        int grid_column_index = 0;
        parseRowProperties(row_node.child("w:trPr"), row_data.row);

        for (pugi::xml_node cell_node = row_node.child("w:tc"); cell_node; cell_node = cell_node.next_sibling("w:tc")) {
            CoreLogic::TableCell cell;
            pugi::xml_node cell_properties = cell_node.child("w:tcPr");

            cell.width_in_points = getCellWidth(cell_node);

            int column_span = 1;
            pugi::xml_node grid_span_node = cell_properties.child("w:gridSpan");
            if (grid_span_node && grid_span_node.attribute("w:val"))
                column_span = std::max(1, grid_span_node.attribute("w:val").as_int(1));
            cell.column_span = column_span;

            int vertical_merge_state = 0;
            pugi::xml_node vertical_merge_node = cell_properties.child("w:vMerge");
            if (vertical_merge_node) {
                std::string merge_value = vertical_merge_node.attribute("w:val").as_string();
                vertical_merge_state = (merge_value == "restart") ? 1 : 2;
            }

            parseCellMargins(cell_properties, table_default_margins, cell);
            parseCellProperties(cell_properties, cell);
            parseCellContent(cell_node, cell.cell_contents, numbering_definition, list_counters,
                             styles_definition, image_relationships,
                             package_root_directory, content_directory);

            row_data.row.table_cells.push_back(cell);
            row_data.grid_column_indices.push_back(grid_column_index);
            row_data.vertical_merge_states.push_back(vertical_merge_state);
            grid_column_index += column_span;
        }
        built_rows.push_back(std::move(row_data));
    }

    // Second pass: compute row_span for vMerge
    for (std::size_t row_index = 0; row_index < built_rows.size(); ++row_index) {
        RowBuildData& current_row = built_rows[row_index];
        for (std::size_t cell_index = 0; cell_index < current_row.row.table_cells.size(); ++cell_index) {
            if (current_row.vertical_merge_states[cell_index] == 2) {
                current_row.row.table_cells[cell_index].row_span = 0;
                continue;
            }
            if (current_row.vertical_merge_states[cell_index] != 1) continue;

            int target_grid_column = current_row.grid_column_indices[cell_index];
            int span_count = 1;
            for (std::size_t next_row_index = row_index + 1; next_row_index < built_rows.size(); ++next_row_index) {
                const RowBuildData& next_row = built_rows[next_row_index];
                bool found_continuation = false;
                for (std::size_t next_cell_index = 0; next_cell_index < next_row.row.table_cells.size(); ++next_cell_index) {
                    if (next_row.grid_column_indices[next_cell_index] == target_grid_column) {
                        found_continuation = (next_row.vertical_merge_states[next_cell_index] == 2);
                        break;
                    }
                }
                if (found_continuation) ++span_count;
                else break;
            }
            current_row.row.table_cells[cell_index].row_span = span_count;
        }
    }

    for (RowBuildData& row_data : built_rows)
        table.table_rows.push_back(std::move(row_data.row));

    return table;
}

} // namespace internal
} // namespace DocumentReaders