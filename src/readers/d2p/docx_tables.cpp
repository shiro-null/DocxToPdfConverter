#include "readers/d2p/docx_tables.h"
#include "readers/d2p/docx_sections.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace DocumentReaders {
namespace internal {

namespace {

    bool containsOnlyEmptyPlaceholderParagraphs(
        const std::vector<CoreLogic::DocumentBlock>& cell_contents
    ) {
        if (cell_contents.empty()) {
            return true;
        }
        for (const CoreLogic::DocumentBlock& block : cell_contents) {
            const auto* paragraph_pointer = std::get_if<CoreLogic::InputParagraph>(&block.block_element);
            if (paragraph_pointer == nullptr) {
                return false;
            }
            if (paragraph_pointer->paragraph_format.is_list_item) {
                return false;
            }
            for (const CoreLogic::InputTextRun& text_run : paragraph_pointer->text_runs) {
                if (!text_run.text_content.empty()) {
                    return false;
                }
            }
        }
        return true;
    }

    bool isTableToggleEnabled(pugi::xml_node toggle_node) {
        if (!toggle_node) {
            return false;
        }
        pugi::xml_attribute value_attribute = toggle_node.attribute("w:val");
        if (!value_attribute) {
            return true;
        }
        const std::string attribute_value = value_attribute.as_string();
        return !(attribute_value == "0" || attribute_value == "false" ||
                 attribute_value == "off" || attribute_value == "none");
    }

    std::string toLowercaseAscii(std::string input_text) {
        std::transform(
            input_text.begin(),
            input_text.end(),
            input_text.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            }
        );
        return input_text;
    }

    bool isSixDigitHexColor(const std::string& candidate_text) {
        if (candidate_text.size() != 6) {
            return false;
        }
        for (unsigned char character : candidate_text) {
            if (!std::isxdigit(character)) {
                return false;
            }
        }
        return true;
    }

    std::string normalizeOptionalHexColor(const std::string& raw_color_value) {
        if (raw_color_value.empty()) {
            return "";
        }
        const std::string lowercase_value = toLowercaseAscii(raw_color_value);
        if (lowercase_value == "auto" || lowercase_value == "clear" ||
            lowercase_value == "nil" || lowercase_value == "none") {
            return "";
        }
        if (raw_color_value.size() == 7 && raw_color_value[0] == '#' &&
            isSixDigitHexColor(raw_color_value.substr(1))) {
            return raw_color_value;
        }
        if (isSixDigitHexColor(raw_color_value)) {
            return "#" + raw_color_value;
        }
        return "";
    }

    void parseTableBorderNode(
        const pugi::xml_node border_node,
        CoreLogic::TableBorderEdge& target_border,
        bool* out_explicitly_defined = nullptr
    ) {
        if (!border_node) {
            return;
        }
        if (out_explicitly_defined != nullptr) {
            *out_explicitly_defined = true;
        }
        const std::string border_value = toLowercaseAscii(border_node.attribute("w:val").as_string());
        if (border_value.empty() || border_value == "none" || border_value == "nil") {
            target_border.has_border = false;
            target_border.thickness_in_points = 0.0f;
            target_border.color.clear();
            return;
        }

        constexpr float DEFAULT_TABLE_BORDER_THICKNESS_IN_POINTS = 0.5f;
        target_border.has_border = true;
        const int size_value = border_node.attribute("w:sz").as_int(0);
        if (size_value > 0) {
            target_border.thickness_in_points = size_value / 8.0f;
        } else {
            target_border.thickness_in_points = DEFAULT_TABLE_BORDER_THICKNESS_IN_POINTS;
        }

        const std::string normalized_color = normalizeOptionalHexColor(border_node.attribute("w:color").as_string());
        if (!normalized_color.empty()) {
            target_border.color = normalized_color;
        }
    }

    struct CellBorderOverrideFlags {
        bool has_explicit_top = false;
        bool has_explicit_bottom = false;
        bool has_explicit_left = false;
        bool has_explicit_right = false;
    };

    void parseBorderGroup(
        const pugi::xml_node border_group_node,
        CoreLogic::TableBorders& borders,
        CellBorderOverrideFlags* out_override_flags = nullptr,
        CoreLogic::TableBorderEdge* out_inside_horizontal_border = nullptr,
        CoreLogic::TableBorderEdge* out_inside_vertical_border = nullptr
    ) {
        if (!border_group_node) {
            return;
        }
        parseTableBorderNode(
            border_group_node.child("w:top"),
            borders.top,
            out_override_flags != nullptr ? &out_override_flags->has_explicit_top : nullptr
        );
        parseTableBorderNode(
            border_group_node.child("w:bottom"),
            borders.bottom,
            out_override_flags != nullptr ? &out_override_flags->has_explicit_bottom : nullptr
        );

        pugi::xml_node left_border_node = border_group_node.child("w:left");
        if (!left_border_node) {
            left_border_node = border_group_node.child("w:start");
        }
        parseTableBorderNode(
            left_border_node,
            borders.left,
            out_override_flags != nullptr ? &out_override_flags->has_explicit_left : nullptr
        );

        pugi::xml_node right_border_node = border_group_node.child("w:right");
        if (!right_border_node) {
            right_border_node = border_group_node.child("w:end");
        }
        parseTableBorderNode(
            right_border_node,
            borders.right,
            out_override_flags != nullptr ? &out_override_flags->has_explicit_right : nullptr
        );

        if (out_inside_horizontal_border != nullptr) {
            parseTableBorderNode(border_group_node.child("w:insideH"), *out_inside_horizontal_border);
        }
        if (out_inside_vertical_border != nullptr) {
            parseTableBorderNode(border_group_node.child("w:insideV"), *out_inside_vertical_border);
        }
    }

    struct TableCellMargins {
        int left_twips = -1;
        int right_twips = -1;
        int top_twips = -1;
        int bottom_twips = -1;
    };

    struct TableInsideBorders {
        CoreLogic::TableBorderEdge inside_horizontal_border;
        CoreLogic::TableBorderEdge inside_vertical_border;
    };

    void recomputeTableBorderSummary(
        CoreLogic::InputTable& table,
        const TableInsideBorders& inside_borders
    ) {
        bool has_any_border = false;
        float maximum_border_thickness = 0.0f;

        auto accumulate_border_edge = [&](const CoreLogic::TableBorderEdge& border_edge) {
            if (!border_edge.has_border) {
                return;
            }
            has_any_border = true;
            if (border_edge.thickness_in_points > maximum_border_thickness) {
                maximum_border_thickness = border_edge.thickness_in_points;
            }
        };

        accumulate_border_edge(table.borders.top);
        accumulate_border_edge(table.borders.bottom);
        accumulate_border_edge(table.borders.left);
        accumulate_border_edge(table.borders.right);
        accumulate_border_edge(inside_borders.inside_horizontal_border);
        accumulate_border_edge(inside_borders.inside_vertical_border);

        table.has_border_lines = has_any_border;
        table.border_line_thickness = maximum_border_thickness;
    }

    void parseCellMargins(
        pugi::xml_node cell_properties_node,
        const TableCellMargins& table_default_margins,
        CoreLogic::TableCell& cell
    ) {
        int left_twips = table_default_margins.left_twips;
        int right_twips = table_default_margins.right_twips;
        int top_twips = table_default_margins.top_twips;
        int bottom_twips = table_default_margins.bottom_twips;

        if (cell_properties_node) {
            pugi::xml_node cell_margins_node = cell_properties_node.child("w:tcMar");
            if (cell_margins_node) {
                pugi::xml_node left_node = cell_margins_node.child("w:left");
                if (!left_node) {
                    left_node = cell_margins_node.child("w:start");
                }
                if (left_node && left_node.attribute("w:w")) {
                    left_twips = left_node.attribute("w:w").as_int(-1);
                }

                pugi::xml_node right_node = cell_margins_node.child("w:right");
                if (!right_node) {
                    right_node = cell_margins_node.child("w:end");
                }
                if (right_node && right_node.attribute("w:w")) {
                    right_twips = right_node.attribute("w:w").as_int(-1);
                }

                pugi::xml_node top_node = cell_margins_node.child("w:top");
                if (top_node && top_node.attribute("w:w")) {
                    top_twips = top_node.attribute("w:w").as_int(-1);
                }

                pugi::xml_node bottom_node = cell_margins_node.child("w:bottom");
                if (bottom_node && bottom_node.attribute("w:w")) {
                    bottom_twips = bottom_node.attribute("w:w").as_int(-1);
                }
            }
        }

        const int resolved_left_margin_in_twips = (left_twips >= 0) ? left_twips : 108;
        const int resolved_right_margin_in_twips = (right_twips >= 0) ? right_twips : 108;
        const int resolved_top_margin_in_twips = (top_twips >= 0) ? top_twips : 0;
        const int resolved_bottom_margin_in_twips = (bottom_twips >= 0) ? bottom_twips : 0;

        cell.padding_left_in_points = resolved_left_margin_in_twips / 20.0f;
        cell.padding_right_in_points = resolved_right_margin_in_twips / 20.0f;
        cell.padding_top_in_points = resolved_top_margin_in_twips / 20.0f;
        cell.padding_bottom_in_points = resolved_bottom_margin_in_twips / 20.0f;
    }

    void applyTablePropertiesNode(
        pugi::xml_node table_properties_node,
        CoreLogic::InputTable& table,
        TableCellMargins& default_margins,
        TableInsideBorders& inside_borders
    ) {
        if (!table_properties_node) {
            return;
        }

        pugi::xml_node justification_node = table_properties_node.child("w:jc");
        if (justification_node) {
            const std::string justification_value = justification_node.attribute("w:val").as_string();
            if (justification_value == "center") {
                table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
            } else if (justification_value == "right" || justification_value == "end") {
                table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Right;
            } else {
                table.table_alignment = CoreLogic::ParagraphFormat::AlignmentType::Left;
            }
        }

        pugi::xml_node indent_node = table_properties_node.child("w:tblInd");
        if (indent_node && indent_node.attribute("w:w")) {
            table.table_indent_in_points = indent_node.attribute("w:w").as_int() / 20.0f;
        }

        pugi::xml_node layout_node = table_properties_node.child("w:tblLayout");
        if (layout_node) {
            const std::string layout_type = layout_node.attribute("w:type").as_string();
            if (layout_type == "autofit") {
                table.layout_type = CoreLogic::InputTable::LayoutType::Autofit;
            }
        }

        pugi::xml_node borders_node = table_properties_node.child("w:tblBorders");
        if (borders_node) {
            parseBorderGroup(
                borders_node,
                table.borders,
                nullptr,
                &inside_borders.inside_horizontal_border,
                &inside_borders.inside_vertical_border
            );
        }

        pugi::xml_node cell_spacing_node = table_properties_node.child("w:tblCellSpacing");
        if (cell_spacing_node && cell_spacing_node.attribute("w:w")) {
            table.cell_spacing = cell_spacing_node.attribute("w:w").as_int() / 20.0f;
        }

        pugi::xml_node cell_margins_node = table_properties_node.child("w:tblCellMar");
        if (cell_margins_node) {
            pugi::xml_node left_node = cell_margins_node.child("w:left");
            if (!left_node) {
                left_node = cell_margins_node.child("w:start");
            }
            if (left_node && left_node.attribute("w:w")) {
                default_margins.left_twips = left_node.attribute("w:w").as_int(-1);
            }

            pugi::xml_node right_node = cell_margins_node.child("w:right");
            if (!right_node) {
                right_node = cell_margins_node.child("w:end");
            }
            if (right_node && right_node.attribute("w:w")) {
                default_margins.right_twips = right_node.attribute("w:w").as_int(-1);
            }

            pugi::xml_node top_node = cell_margins_node.child("w:top");
            if (top_node && top_node.attribute("w:w")) {
                default_margins.top_twips = top_node.attribute("w:w").as_int(-1);
            }

            pugi::xml_node bottom_node = cell_margins_node.child("w:bottom");
            if (bottom_node && bottom_node.attribute("w:w")) {
                default_margins.bottom_twips = bottom_node.attribute("w:w").as_int(-1);
            }
        }
    }

    std::vector<StyleDefinition> parseTableProperties(
        pugi::xml_node table_node,
        const StylesDefinition& styles_definition,
        CoreLogic::InputTable& table,
        TableCellMargins& default_margins,
        TableInsideBorders& inside_borders
    ) {
        pugi::xml_node grid_node = table_node.child("w:tblGrid");
        if (grid_node) {
            for (pugi::xml_node grid_column_node = grid_node.child("w:gridCol");
                 grid_column_node;
                 grid_column_node = grid_column_node.next_sibling("w:gridCol")) {
                const int width_twips = grid_column_node.attribute("w:w").as_int();
                if (width_twips > 0) {
                    table.grid_column_widths.push_back(width_twips / 20.0f);
                }
            }
        }

        pugi::xml_node direct_table_properties = table_node.child("w:tblPr");
        if (direct_table_properties) {
            pugi::xml_node style_node = direct_table_properties.child("w:tblStyle");
            if (style_node) {
                table.table_style_id = style_node.attribute("w:val").as_string();
            }
        }

        const std::vector<StyleDefinition> table_style_chain =
            styles_definition.collectTableStyleInheritanceChain(table.table_style_id);

        for (const StyleDefinition& style_definition : table_style_chain) {
            applyTablePropertiesNode(
                style_definition.table_properties_node,
                table,
                default_margins,
                inside_borders
            );
        }

        applyTablePropertiesNode(
            direct_table_properties,
            table,
            default_margins,
            inside_borders
        );

        recomputeTableBorderSummary(table, inside_borders);
        return table_style_chain;
    }

    void parseRowProperties(pugi::xml_node row_properties_node, CoreLogic::TableRow& row) {
        if (!row_properties_node) {
            return;
        }
        pugi::xml_node row_height_node = row_properties_node.child("w:trHeight");
        if (row_height_node) {
            row.height_in_points = row_height_node.attribute("w:val").as_int() / 20.0f;
            const std::string height_rule = row_height_node.attribute("w:hRule").as_string();
            if (height_rule == "exact") {
                row.height_rule = CoreLogic::TableRow::HeightRule::Exact;
            } else if (height_rule == "auto") {
                row.height_rule = CoreLogic::TableRow::HeightRule::Auto;
            } else if (row.height_in_points > 0.0f) {
                row.height_rule = CoreLogic::TableRow::HeightRule::AtLeast;
            } else {
                row.height_rule = CoreLogic::TableRow::HeightRule::Auto;
            }
        }
        if (pugi::xml_node header_row_node = row_properties_node.child("w:tblHeader")) {
            row.is_header_row = isTableToggleEnabled(header_row_node);
        }
        if (pugi::xml_node cannot_split_node = row_properties_node.child("w:cantSplit")) {
            row.cannot_split_across_pages = isTableToggleEnabled(cannot_split_node);
        }
    }

    void parseCellProperties(
        pugi::xml_node cell_properties_node,
        CoreLogic::TableCell& cell,
        CellBorderOverrideFlags& border_override_flags
    ) {
        if (!cell_properties_node) {
            return;
        }

        pugi::xml_node vertical_alignment_node = cell_properties_node.child("w:vAlign");
        if (vertical_alignment_node) {
            const std::string alignment_value = vertical_alignment_node.attribute("w:val").as_string();
            if (alignment_value == "center") {
                cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Middle;
            } else if (alignment_value == "bottom") {
                cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Bottom;
            } else {
                cell.vertical_alignment = CoreLogic::TableCell::VerticalAlignment::Top;
            }
        }

        pugi::xml_node shading_node = cell_properties_node.child("w:shd");
        if (shading_node) {
            const std::string normalized_shading =
                normalizeOptionalHexColor(shading_node.attribute("w:fill").as_string());
            if (!normalized_shading.empty()) {
                cell.shading_fill = normalized_shading;
            }
        }

        pugi::xml_node borders_node = cell_properties_node.child("w:tcBorders");
        if (borders_node) {
            parseBorderGroup(borders_node, cell.borders, &border_override_flags);
        }

        pugi::xml_node cell_width_node = cell_properties_node.child("w:tcW");
        if (cell_width_node) {
            const std::string width_type = toLowercaseAscii(cell_width_node.attribute("w:type").as_string());
            const float raw_width_value = cell_width_node.attribute("w:w").as_float(0.0f);
            if (raw_width_value > 0.0f) {
                if (width_type == "pct") {
                    cell.width_percent = raw_width_value / 50.0f;
                    cell.width_in_points = 0.0f;
                } else if (width_type.empty() || width_type == "dxa") {
                    cell.width_in_points = raw_width_value / 20.0f;
                    cell.width_percent = 0.0f;
                }
            }
        }
    }

} // namespace

void parseCellContent(
    pugi::xml_node cell_node,
    std::vector<CoreLogic::DocumentBlock>& cell_contents,
    const NumberingDefinition& numbering_definition,
    ListNumberingCounters& list_counters,
    const StylesDefinition& styles_definition,
    const std::map<std::string, std::string>& image_relationships,
    const DocxPackageContext& package_context,
    CoreLogic::PageSetup& current_page_setup
) {
    parseNodeIntoBlocks(
        cell_node,
        cell_contents,
        numbering_definition,
        list_counters,
        styles_definition,
        image_relationships,
        package_context,
        current_page_setup,
        "table_cell"
    );
}

CoreLogic::InputTable parseTable(
    pugi::xml_node table_node,
    const NumberingDefinition& numbering_definition,
    ListNumberingCounters& list_counters,
    const StylesDefinition& styles_definition,
    const std::map<std::string, std::string>& image_relationships,
    const DocxPackageContext& package_context,
    CoreLogic::PageSetup& current_page_setup
) {
    CoreLogic::InputTable table;
    TableCellMargins table_default_margins;
    TableInsideBorders table_inside_borders;
    const std::vector<StyleDefinition> table_style_chain = parseTableProperties(
        table_node,
        styles_definition,
        table,
        table_default_margins,
        table_inside_borders
    );

    struct RowBuildData {
        CoreLogic::TableRow row;
        std::vector<int> grid_column_indices;
        std::vector<int> vertical_merge_states; // 0: none, 1: restart, 2: continue
        std::vector<CellBorderOverrideFlags> cell_border_override_flags;
    };
    std::vector<RowBuildData> built_rows;

    for (pugi::xml_node row_node = table_node.child("w:tr");
         row_node;
         row_node = row_node.next_sibling("w:tr")) {
        RowBuildData row_data;
        pugi::xml_node row_properties_node = row_node.child("w:trPr");
        parseRowProperties(row_properties_node, row_data.row);

        int grid_column_index = 0;
        if (row_properties_node) {
            pugi::xml_node grid_before_node = row_properties_node.child("w:gridBefore");
            if (grid_before_node && grid_before_node.attribute("w:val")) {
                grid_column_index = grid_before_node.attribute("w:val").as_int(0);
            }
        }

        for (pugi::xml_node cell_node = row_node.child("w:tc");
             cell_node;
             cell_node = cell_node.next_sibling("w:tc")) {
            CoreLogic::TableCell cell;
            CellBorderOverrideFlags border_override_flags;
            pugi::xml_node cell_properties = cell_node.child("w:tcPr");

            int column_span = 1;
            if (cell_properties) {
                pugi::xml_node grid_span_node = cell_properties.child("w:gridSpan");
                if (grid_span_node && grid_span_node.attribute("w:val")) {
                    column_span = std::max(1, grid_span_node.attribute("w:val").as_int(1));
                }
            }
            cell.column_span = column_span;

            int vertical_merge_state = 0;
            if (cell_properties) {
                pugi::xml_node vertical_merge_node = cell_properties.child("w:vMerge");
                if (vertical_merge_node) {
                    const std::string merge_value = vertical_merge_node.attribute("w:val").as_string();
                    vertical_merge_state = (merge_value == "restart") ? 1 : 2;
                }
            }

            parseCellMargins(cell_properties, table_default_margins, cell);

            CellBorderOverrideFlags style_cell_border_override_flags;
            for (const StyleDefinition& style_definition : table_style_chain) {
                parseCellProperties(
                    style_definition.table_cell_properties_node,
                    cell,
                    style_cell_border_override_flags
                );
            }

            parseCellProperties(cell_properties, cell, border_override_flags);
            parseCellContent(
                cell_node,
                cell.cell_contents,
                numbering_definition,
                list_counters,
                styles_definition,
                image_relationships,
                package_context,
                current_page_setup
            );

            if (vertical_merge_state == 2 && containsOnlyEmptyPlaceholderParagraphs(cell.cell_contents)) {
                cell.cell_contents.clear();
            }

            row_data.row.table_cells.push_back(std::move(cell));
            row_data.grid_column_indices.push_back(grid_column_index);
            row_data.vertical_merge_states.push_back(vertical_merge_state);
            row_data.cell_border_override_flags.push_back(border_override_flags);
            grid_column_index += column_span;
        }
        built_rows.push_back(std::move(row_data));
    }

    // Áp dụng viền trong w:insideH và w:insideV xuống từng ô nếu ô không tự khai báo w:tcBorders
    const std::size_t total_row_count = built_rows.size();
    for (std::size_t row_index = 0; row_index < total_row_count; ++row_index) {
        RowBuildData& current_row = built_rows[row_index];
        const std::size_t cell_count_in_row = current_row.row.table_cells.size();

        for (std::size_t cell_index = 0; cell_index < cell_count_in_row; ++cell_index) {
            CoreLogic::TableCell& current_cell = current_row.row.table_cells[cell_index];
            const CellBorderOverrideFlags& override_flags = current_row.cell_border_override_flags[cell_index];

            if (table_inside_borders.inside_horizontal_border.has_border) {
                if (row_index > 0 && !override_flags.has_explicit_top) {
                    current_cell.borders.top = table_inside_borders.inside_horizontal_border;
                }
                if (row_index + 1 < total_row_count && !override_flags.has_explicit_bottom) {
                    current_cell.borders.bottom = table_inside_borders.inside_horizontal_border;
                }
            }

            if (table_inside_borders.inside_vertical_border.has_border) {
                if (cell_index > 0 && !override_flags.has_explicit_left) {
                    current_cell.borders.left = table_inside_borders.inside_vertical_border;
                }
                if (cell_index + 1 < cell_count_in_row && !override_flags.has_explicit_right) {
                    current_cell.borders.right = table_inside_borders.inside_vertical_border;
                }
            }
        }
    }

    // Tính số hàng gộp dọc (row_span) và đánh dấu ô nối tiếp bằng row_span = 0
    for (std::size_t row_index = 0; row_index < total_row_count; ++row_index) {
        RowBuildData& current_row = built_rows[row_index];
        for (std::size_t cell_index = 0; cell_index < current_row.row.table_cells.size(); ++cell_index) {
            if (current_row.vertical_merge_states[cell_index] == 2) {
                current_row.row.table_cells[cell_index].row_span = 0;
                continue;
            }
            if (current_row.vertical_merge_states[cell_index] != 1) {
                continue;
            }

            const int target_grid_column = current_row.grid_column_indices[cell_index];
            int vertical_span_count = 1;
            for (std::size_t next_row_index = row_index + 1; next_row_index < total_row_count; ++next_row_index) {
                const RowBuildData& next_row = built_rows[next_row_index];
                bool found_continuation = false;
                for (std::size_t next_cell_index = 0;
                     next_cell_index < next_row.row.table_cells.size();
                     ++next_cell_index) {
                    if (next_row.grid_column_indices[next_cell_index] == target_grid_column) {
                        found_continuation = (next_row.vertical_merge_states[next_cell_index] == 2);
                        break;
                    }
                }
                if (found_continuation) {
                    ++vertical_span_count;
                } else {
                    break;
                }
            }
            current_row.row.table_cells[cell_index].row_span = vertical_span_count;
        }
    }

    for (RowBuildData& row_data : built_rows) {
        table.table_rows.push_back(std::move(row_data.row));
    }

    return table;
}

} // namespace internal
} // namespace DocumentReaders