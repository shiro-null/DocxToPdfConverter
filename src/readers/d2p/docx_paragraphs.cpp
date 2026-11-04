#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_sections.h"
#include "core/d2p/DiagnosticLog.h"
#include "core/d2p/DocumentData.h"
#include <sstream>
#include <algorithm>
#include <functional>
#include <cctype>
#include <cstdlib>

#ifndef UTF8PROC_STATIC
#define UTF8PROC_STATIC
#endif
#include <utf8proc.h>

namespace DocumentReaders {
namespace internal {

namespace {
    struct FloatingBoxInfo {
        bool is_floating = false;
        float offset_x_in_points = 0.0f;
        float offset_y_in_points = 0.0f;
        float width_in_points = 0.0f;
        float height_in_points = 0.0f;
        std::string relative_from_h = "column";
        std::string relative_from_v = "paragraph";
    };

    struct FieldState {
        bool in_complex_field = false;
        std::string accumulated_instruction = "";
        CoreLogic::FieldType current_field_type = CoreLogic::FieldType::None;
    };

    bool isStandaloneKeyword(const std::string& text, const std::string& keyword) {
        size_t pos = text.find(keyword);
        while (pos != std::string::npos) {
            bool char_before_ok = (pos == 0) || !std::isalnum(static_cast<unsigned char>(text[pos - 1]));
            size_t end_pos = pos + keyword.length();
            bool char_after_ok = (end_pos >= text.length()) || !std::isalnum(static_cast<unsigned char>(text[end_pos]));

            if (char_before_ok && char_after_ok) {
                return true;
            }
            pos = text.find(keyword, pos + 1);
        }
        return false;
    }

    CoreLogic::FieldType parseFieldTypeFromInstruction(const std::string& instr_text) {
        if (instr_text.empty()) return CoreLogic::FieldType::None;
        std::string upper_instr = instr_text;
        std::transform(upper_instr.begin(), upper_instr.end(), upper_instr.begin(), ::toupper);

        if (isStandaloneKeyword(upper_instr, "NUMPAGES")) {
            return CoreLogic::FieldType::TotalPages;
        }
        if (isStandaloneKeyword(upper_instr, "PAGE")) {
            return CoreLogic::FieldType::PageNumber;
        }
        return CoreLogic::FieldType::None;
    }

    struct FldCharInfo {
        bool has_fld_char = false;
        std::string fld_char_type = "";
    };

    std::string getLocalName(const char* name) {
        if (!name) return "";
        std::string s(name);
        size_t pos = s.find(':');
        return (pos != std::string::npos) ? s.substr(pos + 1) : s;
    }

    pugi::xml_node findDescendantByLocalName(pugi::xml_node node, const std::string& target_local_name) {
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            if (getLocalName(child.name()) == target_local_name) return child;
            pugi::xml_node descendant = findDescendantByLocalName(child, target_local_name);
            if (descendant) return descendant;
        }
        return {};
    }

    FldCharInfo getFldCharInfo(pugi::xml_node run_node) {
        FldCharInfo info;
        pugi::xml_node fld_char = run_node.child("w:fldChar");
        if (!fld_char) fld_char = findDescendantByLocalName(run_node, "fldChar");
        if (fld_char) {
            info.has_fld_char = true;
            info.fld_char_type = fld_char.attribute("w:fldCharType").as_string();
            if (info.fld_char_type.empty()) {
                info.fld_char_type = fld_char.attribute("fldCharType").as_string();
            }
        }
        return info;
    }

    std::string getInstrText(pugi::xml_node run_node) {
        pugi::xml_node instr_node = run_node.child("w:instrText");
        if (!instr_node) instr_node = findDescendantByLocalName(run_node, "instrText");
        if (instr_node) {
            return instr_node.text().as_string();
        }
        return "";
    }

    std::string normalizeToNFC(const std::string& input_text) {
        if (input_text.empty()) return "";
        utf8proc_uint8_t* result = utf8proc_NFC(reinterpret_cast<const utf8proc_uint8_t*>(input_text.c_str()));
        if (!result) return input_text;
        std::string normalized_str(reinterpret_cast<char*>(result));
        free(result);
        return normalized_str;
    }

    bool isPlaceholderText(const std::string& text) {
        if (text.empty()) return false;
        std::string lower = text;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (lower.find("choisissez un") != std::string::npos ||
            lower.find("choose an item") != std::string::npos ||
            lower.find("choose an element") != std::string::npos ||
            lower.find("select an item") != std::string::npos) {
            return true;
        }
        return false;
    }

    void parseVmlShapeGeometry(pugi::xml_node shape_node, FloatingBoxInfo& box_info) {
        if (!shape_node) return;
        std::string style_attribute = shape_node.attribute("style").as_string();
        if (style_attribute.empty()) return;

        box_info.is_floating = (style_attribute.find("position:absolute") != std::string::npos);

        std::istringstream style_stream(style_attribute);
        std::string token;
        while (std::getline(style_stream, token, ';')) {
            size_t colon_position = token.find(':');
            if (colon_position == std::string::npos) continue;
            std::string key = token.substr(0, colon_position);
            std::string value = token.substr(colon_position + 1);
            while (!key.empty() && key.back() == ' ') key.pop_back();
            while (!value.empty() && value.front() == ' ') value.erase(0, 1);

            try {
                if (key == "width") box_info.width_in_points = std::stof(value);
                else if (key == "height") box_info.height_in_points = std::stof(value);
                else if (key == "margin-left") box_info.offset_x_in_points = std::stof(value);
                else if (key == "margin-top") box_info.offset_y_in_points = std::stof(value);
                else if (key == "mso-position-horizontal-relative") box_info.relative_from_h = value;
                else if (key == "mso-position-vertical-relative") box_info.relative_from_v = value;
            } catch (...) {}
        }
    }

    void parseDrawingMLGeometry(pugi::xml_node drawing_node, FloatingBoxInfo& box_info) {
        if (!drawing_node) return;

        pugi::xml_node anchor_node = findDescendantByLocalName(drawing_node, "anchor");
        box_info.is_floating = (anchor_node != nullptr);

        pugi::xml_node extent_node = findDescendantByLocalName(drawing_node, "extent");
        if (extent_node) {
            box_info.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
            box_info.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
        }

        if (anchor_node) {
            pugi::xml_node pos_h = findDescendantByLocalName(anchor_node, "positionH");
            if (pos_h) {
                box_info.relative_from_h = pos_h.attribute("relativeFrom").as_string("column");
                pugi::xml_node offset_node = findDescendantByLocalName(pos_h, "posOffset");
                if (offset_node) {
                    box_info.offset_x_in_points = offset_node.text().as_int() / 12700.0f;
                }
            }

            pugi::xml_node pos_v = findDescendantByLocalName(anchor_node, "positionV");
            if (pos_v) {
                box_info.relative_from_v = pos_v.attribute("relativeFrom").as_string("paragraph");
                pugi::xml_node offset_node = findDescendantByLocalName(pos_v, "posOffset");
                if (offset_node) {
                    box_info.offset_y_in_points = offset_node.text().as_int() / 12700.0f;
                }
            }
        }
    }

    std::string getCustomXmlBoundValue(pugi::xml_node sdt_node, const DocxPackageContext& ctx) {
        pugi::xml_node sdt_pr = sdt_node.child("w:sdtPr");
        if (!sdt_pr) sdt_pr = findDescendantByLocalName(sdt_node, "sdtPr");
        if (!sdt_pr) return "";

        pugi::xml_node data_binding = sdt_pr.child("w:dataBinding");
        if (!data_binding) data_binding = findDescendantByLocalName(sdt_pr, "dataBinding");
        if (!data_binding) return "";

        std::string xpath_str = data_binding.attribute("w:xpath").as_string();
        if (xpath_str.empty()) xpath_str = data_binding.attribute("xpath").as_string();
        if (xpath_str.empty()) return "";

        std::string target_element = xpath_str;
        size_t last_slash = target_element.rfind('/');
        if (last_slash != std::string::npos) target_element = target_element.substr(last_slash + 1);
        size_t bracket_pos = target_element.find('[');
        if (bracket_pos != std::string::npos) target_element = target_element.substr(0, bracket_pos);
        size_t colon_pos = target_element.find(':');
        if (colon_pos != std::string::npos) target_element = target_element.substr(colon_pos + 1);

        if (target_element.empty()) return "";

        for (const auto& [cache_key, cache_xml] : ctx.xml_cache) {
            std::string key = cache_key;
            std::transform(key.begin(), key.end(), key.begin(), ::tolower);
            if ((key.find("customxml") != std::string::npos || key.find("item") != std::string::npos) &&
                key.find(".xml") != std::string::npos && key.find(".rels") == std::string::npos) {
                
                pugi::xml_document xml_doc;
                if (xml_doc.load_string(cache_xml.c_str())) {
                    pugi::xml_node target_node = findDescendantByLocalName(xml_doc, target_element);
                    if (target_node) {
                        std::string value = target_node.text().as_string();
                        if (!value.empty() && !isPlaceholderText(value)) return normalizeToNFC(value);
                    }
                }
            }
        }
        return "";
    }

    void extractTxbxContent(pugi::xml_node txbx_node, ParagraphExtraction& extraction,
                            const StylesDefinition& styles_definition,
                            const CoreLogic::InputTextRun& base_run_style,
                            const std::map<std::string, std::string>& image_relationships,
                            const DocxPackageContext& ctx,
                            const CoreLogic::PageSetup& current_page_setup,
                            const FloatingBoxInfo& box_info) {
        if (!txbx_node) return;

        float margin_left = current_page_setup.margin_left_in_points > 0 ? current_page_setup.margin_left_in_points : 72.0f;
        float margin_top = current_page_setup.margin_top_in_points > 0 ? current_page_setup.margin_top_in_points : 72.0f;

        float abs_x = box_info.offset_x_in_points;
        if (box_info.relative_from_h != "page") {
            abs_x += margin_left;
        }

        float abs_y = box_info.offset_y_in_points;
        if (box_info.relative_from_v != "page") {
            abs_y += margin_top;
        }

        for (pugi::xml_node child = txbx_node.first_child(); child; child = child.next_sibling()) {
            std::string child_local = getLocalName(child.name());

            if (child_local == "p") {
                CoreLogic::InputParagraph inner_paragraph;
                std::string paragraph_style_id = "";
                pugi::xml_node style_node = child.child("w:pPr").child("w:pStyle");
                if (style_node) paragraph_style_id = style_node.attribute("w:val").as_string();

                styles_definition.applyParagraphStyleBase(inner_paragraph.paragraph_format, paragraph_style_id);
                extractParagraphProperties(child, inner_paragraph);

                ParagraphExtraction p_extraction;
                extractRunsRecursive(child, p_extraction, styles_definition, base_run_style,
                                     image_relationships, ctx, current_page_setup);
                inner_paragraph.text_runs = std::move(p_extraction.text_runs);

                if (!inner_paragraph.text_runs.empty()) {
                    if (box_info.is_floating) {
                        inner_paragraph.paragraph_format.is_floating = true;
                        inner_paragraph.paragraph_format.offset_x_in_points = abs_x;
                        inner_paragraph.paragraph_format.offset_y_in_points = abs_y;
                        inner_paragraph.paragraph_format.width_in_points = box_info.width_in_points;
                        inner_paragraph.paragraph_format.height_in_points = box_info.height_in_points;
                        inner_paragraph.paragraph_format.relative_from_h = "page";
                        inner_paragraph.paragraph_format.relative_from_v = "page";

                        extraction.floating_paragraphs.push_back(inner_paragraph);
                    } else {
                        for (const auto& run : inner_paragraph.text_runs) {
                            if (!isPlaceholderText(run.text_content)) {
                                extraction.text_runs.push_back(run);
                            }
                        }
                    }
                }
            } else {
                ParagraphExtraction generic_extraction;
                extractRunsRecursive(child, generic_extraction, styles_definition, base_run_style,
                                     image_relationships, ctx, current_page_setup);
                for (const auto& run : generic_extraction.text_runs) {
                    if (!isPlaceholderText(run.text_content)) {
                        extraction.text_runs.push_back(run);
                    }
                }
            }
        }
    }

    void processDrawingNode(pugi::xml_node drawing_node, ParagraphExtraction& extraction,
                            const StylesDefinition& styles_definition,
                            const CoreLogic::InputTextRun& current_run,
                            const std::map<std::string, std::string>& image_relationships,
                            const DocxPackageContext& ctx,
                            const CoreLogic::PageSetup& current_page_setup) {
        if (!drawing_node) return;

        FloatingBoxInfo box_info;
        parseDrawingMLGeometry(drawing_node, box_info);

        pugi::xml_node blip_node = findDescendantByLocalName(drawing_node, "blip");
        if (blip_node) {
            std::string relationship_id = blip_node.attribute("r:embed").as_string();
            if (relationship_id.empty()) relationship_id = blip_node.attribute("embed").as_string();
            auto it = image_relationships.find(relationship_id);
            if (it != image_relationships.end()) {
                CoreLogic::InputImage image;
                image.image_file_path = resolveRelationshipTargetPath(
                    ctx.package_root_directory, ctx.content_directory, it->second).string();
                image.width_in_points = box_info.width_in_points;
                image.height_in_points = box_info.height_in_points;
                image.is_floating = box_info.is_floating;
                image.offset_x_in_points = box_info.offset_x_in_points;
                image.offset_y_in_points = box_info.offset_y_in_points;
                extraction.images.push_back(image);
            }
        }

        pugi::xml_node txbx_node = findDescendantByLocalName(drawing_node, "txbxContent");
        if (txbx_node) {
            extractTxbxContent(txbx_node, extraction, styles_definition, current_run,
                               image_relationships, ctx, current_page_setup, box_info);
        }
    }

    void processPictNode(pugi::xml_node pict_node, ParagraphExtraction& extraction,
                         const StylesDefinition& styles_definition,
                         const CoreLogic::InputTextRun& current_run,
                         const std::map<std::string, std::string>& image_relationships,
                         const DocxPackageContext& ctx,
                         const CoreLogic::PageSetup& current_page_setup) {
        if (!pict_node) return;

        FloatingBoxInfo box_info;
        pugi::xml_node shape_node = findDescendantByLocalName(pict_node, "shape");
        if (!shape_node) shape_node = findDescendantByLocalName(pict_node, "rect");
        parseVmlShapeGeometry(shape_node, box_info);

        pugi::xml_node imagedata_node = findDescendantByLocalName(pict_node, "imagedata");
        if (imagedata_node) {
            std::string relationship_id = imagedata_node.attribute("r:id").as_string();
            if (relationship_id.empty()) relationship_id = imagedata_node.attribute("id").as_string();
            auto it = image_relationships.find(relationship_id);
            if (it != image_relationships.end()) {
                CoreLogic::InputImage image;
                image.image_file_path = resolveRelationshipTargetPath(
                    ctx.package_root_directory, ctx.content_directory, it->second).string();
                image.width_in_points = box_info.width_in_points;
                image.height_in_points = box_info.height_in_points;
                image.is_floating = box_info.is_floating;
                image.offset_x_in_points = box_info.offset_x_in_points;
                image.offset_y_in_points = box_info.offset_y_in_points;
                extraction.images.push_back(image);
            }
        }

        pugi::xml_node txbx_node = findDescendantByLocalName(pict_node, "txbxContent");
        if (txbx_node) {
            extractTxbxContent(txbx_node, extraction, styles_definition, current_run,
                               image_relationships, ctx, current_page_setup, box_info);
        }
    }

    void processRunNode(pugi::xml_node run_node, ParagraphExtraction& extraction,
                        const StylesDefinition& styles_definition,
                        const CoreLogic::InputTextRun& base_run_style,
                        const std::map<std::string, std::string>& image_relationships,
                        const DocxPackageContext& ctx,
                        const CoreLogic::PageSetup& current_page_setup,
                        CoreLogic::FieldType field_type) {
        if (run_node.child("w:footnoteReference") || run_node.child("w:endnoteReference")) return;

        pugi::xml_node run_properties_node = run_node.child("w:rPr");
        if (run_properties_node && run_properties_node.child("w:vanish")) return;

        CoreLogic::InputTextRun current_run = base_run_style;
        if (run_properties_node && run_properties_node.child("w:rStyle")) {
            styles_definition.applyCharacterStyleBase(current_run,
                run_properties_node.child("w:rStyle").attribute("w:val").as_string());
        }
        parseRunProperties(run_properties_node, current_run, styles_definition.themeFonts());

        std::vector<pugi::xml_node> drawing_nodes;
        std::vector<pugi::xml_node> pict_nodes;

        std::function<void(pugi::xml_node)> collectShapes = [&](pugi::xml_node parent) {
            for (pugi::xml_node child = parent.first_child(); child; child = child.next_sibling()) {
                std::string clocal = getLocalName(child.name());
                if (clocal == "AlternateContent") {
                    pugi::xml_node choice = child.child("mc:Choice");
                    if (!choice) choice = findDescendantByLocalName(child, "Choice");
                    if (choice) {
                        collectShapes(choice);
                    } else {
                        pugi::xml_node fallback = child.child("mc:Fallback");
                        if (!fallback) fallback = findDescendantByLocalName(child, "Fallback");
                        if (fallback) collectShapes(fallback);
                    }
                } else if (clocal == "drawing") {
                    drawing_nodes.push_back(child);
                } else if (clocal == "pict") {
                    pict_nodes.push_back(child);
                } else if (clocal != "t" && clocal != "rPr" && clocal != "br" && clocal != "tab" && clocal != "sym" &&
                           clocal != "cr" && clocal != "noBreakHyphen" && clocal != "instrText" && clocal != "fldChar") {
                    collectShapes(child);
                }
            }
        };

        collectShapes(run_node);

        for (pugi::xml_node drawing_node : drawing_nodes) {
            processDrawingNode(drawing_node, extraction, styles_definition, current_run,
                               image_relationships, ctx, current_page_setup);
        }

        for (pugi::xml_node pict_node : pict_nodes) {
            processPictNode(pict_node, extraction, styles_definition, current_run,
                            image_relationships, ctx, current_page_setup);
        }

        for (pugi::xml_node child = run_node.first_child(); child; child = child.next_sibling()) {
            std::string node_local = getLocalName(child.name());
            CoreLogic::InputTextRun run = current_run;
            if (node_local == "t") {
                std::string raw_text = child.text().as_string();
                if (raw_text.empty() || isPlaceholderText(raw_text)) continue;
                run.text_content = normalizeToNFC(raw_text);
                run.field_type = field_type;
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "cr") {
                run.text_content = "\n";
                run.field_type = field_type;
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "noBreakHyphen") {
                run.text_content = "\xE2\x80\x91"; // U+2011 Non-breaking hyphen
                run.field_type = field_type;
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "sym") {
                std::string font_family = child.attribute("w:font").as_string();
                std::string char_hex = child.attribute("w:char").as_string();
                if (!font_family.empty()) run.font_family = font_family;
                if (!char_hex.empty()) {
                    try {
                        uint32_t code_point = static_cast<uint32_t>(std::strtoul(char_hex.c_str(), nullptr, 16));
                        char utf8_buf[5] = {0};
                        if (code_point <= 0x7F) {
                            utf8_buf[0] = static_cast<char>(code_point);
                        } else if (code_point <= 0x7FF) {
                            utf8_buf[0] = static_cast<char>(0xC0 | (code_point >> 6));
                            utf8_buf[1] = static_cast<char>(0x80 | (code_point & 0x3F));
                        } else if (code_point <= 0xFFFF) {
                            utf8_buf[0] = static_cast<char>(0xE0 | (code_point >> 12));
                            utf8_buf[1] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
                            utf8_buf[2] = static_cast<char>(0x80 | (code_point & 0x3F));
                        } else if (code_point <= 0x10FFFF) {
                            utf8_buf[0] = static_cast<char>(0xF0 | (code_point >> 18));
                            utf8_buf[1] = static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
                            utf8_buf[2] = static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
                            utf8_buf[3] = static_cast<char>(0x80 | (code_point & 0x3F));
                        }
                        run.text_content = utf8_buf;
                        run.field_type = field_type;
                        extraction.text_runs.push_back(run);
                    } catch (...) {}
                }
            }
            else if (node_local == "br") {
                if (child.attribute("w:type").as_string() == std::string("page") ||
                    child.attribute("type").as_string() == std::string("page")) {
                    extraction.contains_page_break = true;
                    continue;
                }
                run.text_content = "\n";
                run.field_type = field_type;
                extraction.text_runs.push_back(run);
            }
            else if (node_local == "tab") {
                run.text_content = "\t";
                run.field_type = field_type;
                extraction.text_runs.push_back(run);
            }
        }
    }

    void extractRunsRecursiveImpl(pugi::xml_node node, ParagraphExtraction& extraction,
                                  const StylesDefinition& styles_definition,
                                  const CoreLogic::InputTextRun& base_run_style,
                                  const std::map<std::string, std::string>& image_relationships,
                                  const DocxPackageContext& ctx,
                                  const CoreLogic::PageSetup& current_page_setup,
                                  CoreLogic::FieldType inherited_field_type,
                                  FieldState& field_state) {
        if (!node) return;

        const std::string node_local = getLocalName(node.name());

        if (node_local == "fldSimple") {
            std::string instr = node.attribute("w:instr").as_string();
            if (instr.empty()) instr = node.attribute("instr").as_string();
            CoreLogic::FieldType simple_field_type = parseFieldTypeFromInstruction(instr);
            CoreLogic::FieldType effective_simple_type = (simple_field_type != CoreLogic::FieldType::None)
                                                          ? simple_field_type
                                                          : inherited_field_type;

            for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
                extractRunsRecursiveImpl(child, extraction, styles_definition, base_run_style,
                                         image_relationships, ctx, current_page_setup,
                                         effective_simple_type, field_state);
            }
            return;
        }

        if (node_local == "instrText" || node_local == "fldChar") {
            return;
        }

        if (node_local == "r") {
            FldCharInfo fld_info = getFldCharInfo(node);
            if (fld_info.has_fld_char) {
                if (fld_info.fld_char_type == "begin") {
                    field_state.in_complex_field = true;
                    field_state.accumulated_instruction.clear();
                    field_state.current_field_type = CoreLogic::FieldType::None;
                } else if (fld_info.fld_char_type == "separate") {
                    field_state.current_field_type = parseFieldTypeFromInstruction(field_state.accumulated_instruction);
                } else if (fld_info.fld_char_type == "end") {
                    field_state.in_complex_field = false;
                    field_state.accumulated_instruction.clear();
                    field_state.current_field_type = CoreLogic::FieldType::None;
                }
            }

            std::string instr = getInstrText(node);
            if (!instr.empty() && field_state.in_complex_field) {
                field_state.accumulated_instruction += instr;
                field_state.current_field_type = parseFieldTypeFromInstruction(field_state.accumulated_instruction);
            }

            CoreLogic::FieldType effective_ft = (inherited_field_type != CoreLogic::FieldType::None)
                                                ? inherited_field_type
                                                : field_state.current_field_type;

            if (effective_ft == CoreLogic::FieldType::None && field_state.in_complex_field && !field_state.accumulated_instruction.empty()) {
                effective_ft = parseFieldTypeFromInstruction(field_state.accumulated_instruction);
                field_state.current_field_type = effective_ft;
            }

            processRunNode(node, extraction, styles_definition, base_run_style,
                           image_relationships, ctx, current_page_setup, effective_ft);
            return;
        }

        if (node_local == "AlternateContent") {
            pugi::xml_node choice = node.child("mc:Choice");
            if (!choice) choice = findDescendantByLocalName(node, "Choice");
            if (choice) {
                extractRunsRecursiveImpl(choice, extraction, styles_definition, base_run_style,
                                         image_relationships, ctx, current_page_setup,
                                         inherited_field_type, field_state);
                return;
            }
            pugi::xml_node fallback = node.child("mc:Fallback");
            if (!fallback) fallback = findDescendantByLocalName(node, "Fallback");
            if (fallback) {
                extractRunsRecursiveImpl(fallback, extraction, styles_definition, base_run_style,
                                         image_relationships, ctx, current_page_setup,
                                         inherited_field_type, field_state);
                return;
            }
        }

        if (node_local == "sdt") {
            pugi::xml_node sdt_pr = node.child("w:sdtPr");
            if (!sdt_pr) sdt_pr = findDescendantByLocalName(node, "sdtPr");

            bool is_showing_placeholder = false;
            if (sdt_pr) {
                pugi::xml_node showing_plc = sdt_pr.child("w:showingPlcHdr");
                if (!showing_plc) showing_plc = findDescendantByLocalName(sdt_pr, "showingPlcHdr");
                if (showing_plc) is_showing_placeholder = true;
            }

            std::string bound_value = getCustomXmlBoundValue(node, ctx);
            if (!bound_value.empty() && !isPlaceholderText(bound_value)) {
                CoreLogic::InputTextRun run = base_run_style;
                pugi::xml_node sdt_content = node.child("w:sdtContent");
                if (!sdt_content) sdt_content = findDescendantByLocalName(node, "sdtContent");
                if (sdt_content) {
                    pugi::xml_node inner_rPr = findDescendantByLocalName(sdt_content, "rPr");
                    if (inner_rPr) {
                        parseRunProperties(inner_rPr, run, styles_definition.themeFonts());
                    }
                }
                run.text_content = bound_value;
                run.field_type = inherited_field_type;
                extraction.text_runs.push_back(run);
                return;
            }

            pugi::xml_node sdt_content = node.child("w:sdtContent");
            if (!sdt_content) sdt_content = findDescendantByLocalName(node, "sdtContent");
            if (sdt_content && !is_showing_placeholder) {
                ParagraphExtraction sdt_extraction;
                for (pugi::xml_node child = sdt_content.first_child(); child; child = child.next_sibling()) {
                    extractRunsRecursiveImpl(child, sdt_extraction, styles_definition, base_run_style,
                                             image_relationships, ctx, current_page_setup,
                                             inherited_field_type, field_state);
                }
                for (const auto& run : sdt_extraction.text_runs) {
                    if (!isPlaceholderText(run.text_content)) extraction.text_runs.push_back(run);
                }
                for (const auto& img : sdt_extraction.images) extraction.images.push_back(img);
                for (auto& float_p : sdt_extraction.floating_paragraphs) extraction.floating_paragraphs.push_back(std::move(float_p));
                if (sdt_extraction.contains_page_break) extraction.contains_page_break = true;
            }
            return;
        }

        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            extractRunsRecursiveImpl(child, extraction, styles_definition, base_run_style,
                                     image_relationships, ctx, current_page_setup,
                                     inherited_field_type, field_state);
        }
    }
} // anonymous namespace

void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                          const StylesDefinition& styles_definition,
                          const CoreLogic::InputTextRun& base_run_style,
                          const std::map<std::string, std::string>& image_relationships,
                          const DocxPackageContext& ctx,
                          const CoreLogic::PageSetup& current_page_setup) {
    FieldState field_state;
    extractRunsRecursiveImpl(node, extraction, styles_definition, base_run_style,
                             image_relationships, ctx, current_page_setup,
                             CoreLogic::FieldType::None, field_state);
}

} // namespace internal
} // namespace DocumentReaders