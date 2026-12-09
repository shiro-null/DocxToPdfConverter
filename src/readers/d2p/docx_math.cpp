#include "readers/d2p/docx_math.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/LegacySymbolEncodingTable.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace DocumentReaders {
namespace internal {

namespace {

    enum class OmmlNodeCategory {
        Sequence,
        Run,
        Fraction,
        Superscript,
        Subscript,
        SubSuperscript,
        PreSubSuperscript,
        Radical,
        NaryOperator,
        Delimiter,
        Matrix,
        Accent,
        Bar,
        FunctionApplication,
        LowerLimit,
        UpperLimit
    };

    struct OmmlSyntaxNode {
        OmmlNodeCategory category = OmmlNodeCategory::Sequence;

        std::string text_content = "";
        std::string font_family = "";
        float font_size_in_points = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        std::string text_color = "";

        std::string primary_symbol = "";
        std::string secondary_symbol = "";
        std::string tertiary_symbol = "";
        std::string layout_variant = "";
        bool hide_first_auxiliary = false;
        bool hide_second_auxiliary = false;

        std::vector<OmmlSyntaxNode> children;
        std::vector<std::vector<OmmlSyntaxNode>> matrix_rows;
    };

    std::string getLocalTagName(const char* qualified_tag_name) {
        if (qualified_tag_name == nullptr) {
            return "";
        }
        const std::string full_tag_name(qualified_tag_name);
        const std::size_t colon_position = full_tag_name.find(':');
        return (colon_position != std::string::npos)
            ? full_tag_name.substr(colon_position + 1)
            : full_tag_name;
    }

    std::string convertAsciiLowercase(std::string source_text) {
        std::transform(
            source_text.begin(),
            source_text.end(),
            source_text.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            }
        );
        return source_text;
    }

    pugi::xml_node findDirectChildByLocalTagName(
        pugi::xml_node parent_node,
        const std::string& target_local_name
    ) {
        for (pugi::xml_node child_node = parent_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalTagName(child_node.name()) == target_local_name) {
                return child_node;
            }
        }
        return {};
    }

    std::string readOmmlAttributeValue(
        pugi::xml_node element_node,
        const std::string& attribute_local_name,
        const std::string& default_value = ""
    ) {
        if (!element_node) {
            return default_value;
        }
        for (pugi::xml_attribute attribute : element_node.attributes()) {
            const std::string attribute_name = attribute.name();
            const std::size_t colon_position = attribute_name.find(':');
            const std::string local_attribute_name = (colon_position != std::string::npos)
                ? attribute_name.substr(colon_position + 1)
                : attribute_name;
            if (local_attribute_name == attribute_local_name) {
                return attribute.value();
            }
        }
        return default_value;
    }

    bool readOmmlBooleanAttribute(
        pugi::xml_node property_container_node,
        const std::string& child_tag_local_name,
        bool default_value
    ) {
        pugi::xml_node flag_node = findDirectChildByLocalTagName(property_container_node, child_tag_local_name);
        if (!flag_node) {
            return default_value;
        }
        const std::string raw_value = convertAsciiLowercase(readOmmlAttributeValue(flag_node, "val", ""));
        if (raw_value.empty()) {
            return true;
        }
        return !(raw_value == "0" || raw_value == "false" || raw_value == "off");
    }

    std::string readOmmlStringProperty(
        pugi::xml_node property_container_node,
        const std::string& child_tag_local_name,
        const std::string& default_value
    ) {
        pugi::xml_node value_node = findDirectChildByLocalTagName(property_container_node, child_tag_local_name);
        if (!value_node) {
            return default_value;
        }
        return readOmmlAttributeValue(value_node, "val", default_value);
    }

    void appendUtf8CodePointLocal(std::uint32_t code_point, std::string& target_string) {
        if (code_point <= 0x7FU) {
            target_string.push_back(static_cast<char>(code_point));
        } else if (code_point <= 0x7FFU) {
            target_string.push_back(static_cast<char>(0xC0U | (code_point >> 6)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else if (code_point <= 0xFFFFU) {
            target_string.push_back(static_cast<char>(0xE0U | (code_point >> 12)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else if (code_point <= 0x10FFFFU) {
            target_string.push_back(static_cast<char>(0xF0U | (code_point >> 18)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 12) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
            target_string.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        }
    }

    // Ánh xạ thuộc tính <m:scr> của OMML sang khối ký tự toán học Unicode chuẩn (U+1D400..U+1D7FF)
    std::string applyMathematicalScriptAlphabet(
        const std::string& source_text,
        const std::string& script_variant,
        bool is_bold,
        bool is_italic
    ) {
        if (script_variant.empty() || script_variant == "roman") {
            return source_text;
        }

        std::string mapped_output;
        mapped_output.reserve(source_text.size() * 2);

        for (unsigned char byte_value : source_text) {
            std::uint32_t mapped_code_point = static_cast<std::uint32_t>(byte_value);
            const bool is_upper = (byte_value >= 'A' && byte_value <= 'Z');
            const bool is_lower = (byte_value >= 'a' && byte_value <= 'z');
            const bool is_digit = (byte_value >= '0' && byte_value <= '9');

            if (script_variant == "double-struck") {
                if (is_upper) {
                    switch (byte_value) {
                        case 'C': mapped_code_point = 0x2102U; break;
                        case 'H': mapped_code_point = 0x210DU; break;
                        case 'N': mapped_code_point = 0x2115U; break;
                        case 'P': mapped_code_point = 0x2119U; break;
                        case 'Q': mapped_code_point = 0x211AU; break;
                        case 'R': mapped_code_point = 0x211DU; break;
                        case 'Z': mapped_code_point = 0x2124U; break;
                        default: mapped_code_point = 0x1D538U + (byte_value - 'A'); break;
                    }
                } else if (is_lower) {
                    mapped_code_point = 0x1D552U + (byte_value - 'a');
                } else if (is_digit) {
                    mapped_code_point = 0x1D7D8U + (byte_value - '0');
                }
            } else if (script_variant == "script") {
                if (is_upper) {
                    if (is_bold) {
                        mapped_code_point = 0x1D4D0U + (byte_value - 'A');
                    } else {
                        switch (byte_value) {
                            case 'B': mapped_code_point = 0x212CU; break;
                            case 'E': mapped_code_point = 0x2130U; break;
                            case 'F': mapped_code_point = 0x2131U; break;
                            case 'H': mapped_code_point = 0x210BU; break;
                            case 'I': mapped_code_point = 0x2110U; break;
                            case 'L': mapped_code_point = 0x2112U; break;
                            case 'M': mapped_code_point = 0x2133U; break;
                            case 'R': mapped_code_point = 0x211BU; break;
                            default: mapped_code_point = 0x1D49CU + (byte_value - 'A'); break;
                        }
                    }
                } else if (is_lower) {
                    if (is_bold) {
                        mapped_code_point = 0x1D4EAU + (byte_value - 'a');
                    } else {
                        switch (byte_value) {
                            case 'e': mapped_code_point = 0x212FU; break;
                            case 'g': mapped_code_point = 0x210AU; break;
                            case 'o': mapped_code_point = 0x2134U; break;
                            default: mapped_code_point = 0x1D4B6U + (byte_value - 'a'); break;
                        }
                    }
                }
            } else if (script_variant == "fraktur") {
                if (is_upper) {
                    if (is_bold) {
                        mapped_code_point = 0x1D56CU + (byte_value - 'A');
                    } else {
                        switch (byte_value) {
                            case 'C': mapped_code_point = 0x212DU; break;
                            case 'H': mapped_code_point = 0x210CU; break;
                            case 'I': mapped_code_point = 0x2111U; break;
                            case 'R': mapped_code_point = 0x211CU; break;
                            case 'Z': mapped_code_point = 0x2128U; break;
                            default: mapped_code_point = 0x1D504U + (byte_value - 'A'); break;
                        }
                    }
                } else if (is_lower) {
                    mapped_code_point = (is_bold ? 0x1D586U : 0x1D51EU) + (byte_value - 'a');
                }
            } else if (script_variant == "sans-serif") {
                if (is_upper) {
                    const std::uint32_t base = is_bold
                        ? (is_italic ? 0x1D63CU : 0x1D5D4U)
                        : (is_italic ? 0x1D608U : 0x1D5A0U);
                    mapped_code_point = base + (byte_value - 'A');
                } else if (is_lower) {
                    const std::uint32_t base = is_bold
                        ? (is_italic ? 0x1D656U : 0x1D5EEU)
                        : (is_italic ? 0x1D622U : 0x1D5BAU);
                    mapped_code_point = base + (byte_value - 'a');
                } else if (is_digit) {
                    mapped_code_point = (is_bold ? 0x1D7ECU : 0x1D7E2U) + (byte_value - '0');
                }
            } else if (script_variant == "monospace") {
                if (is_upper) {
                    mapped_code_point = 0x1D670U + (byte_value - 'A');
                } else if (is_lower) {
                    mapped_code_point = 0x1D68AU + (byte_value - 'a');
                } else if (is_digit) {
                    mapped_code_point = 0x1D7F6U + (byte_value - '0');
                }
            }

            appendUtf8CodePointLocal(mapped_code_point, mapped_output);
        }
        return mapped_output;
    }

    bool containsAsciiAlphabeticCharacter(const std::string& utf8_text) {
        for (unsigned char byte_value : utf8_text) {
            if ((byte_value >= 'A' && byte_value <= 'Z') ||
                (byte_value >= 'a' && byte_value <= 'z')) {
                return true;
            }
        }
        return false;
    }

    bool isKnownMathFunctionIdentifier(const std::string& candidate_text) {
        const std::string lowercase_candidate = convertAsciiLowercase(candidate_text);
        static const std::vector<std::string> STANDARD_FUNCTION_NAMES = {
            "sin", "cos", "tan", "cot", "sec", "csc",
            "arcsin", "arccos", "arctan",
            "sinh", "cosh", "tanh", "coth",
            "log", "ln", "lg", "exp",
            "lim", "liminf", "limsup",
            "max", "min", "sup", "inf",
            "arg", "det", "dim", "gcd", "hom", "ker", "pr"
        };
        return std::find(
            STANDARD_FUNCTION_NAMES.begin(),
            STANDARD_FUNCTION_NAMES.end(),
            lowercase_candidate
        ) != STANDARD_FUNCTION_NAMES.end();
    }

    std::string normalizeMathJustificationToken(const std::string& raw_justification) {
        const std::string lowercase_value = convertAsciiLowercase(raw_justification);
        if (lowercase_value == "left" || lowercase_value == "start") {
            return "left";
        }
        if (lowercase_value == "right" || lowercase_value == "end") {
            return "right";
        }
        return "center";
    }

    std::string mapAlignmentEnumToJustificationToken(CoreLogic::ParagraphFormat::AlignmentType alignment) {
        if (alignment == CoreLogic::ParagraphFormat::AlignmentType::Right) {
            return "right";
        }
        if (alignment == CoreLogic::ParagraphFormat::AlignmentType::Center) {
            return "center";
        }
        return "left";
    }

    CoreLogic::InputTextRun buildDefaultMathRunStyle(
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const DocxPackageContext& package_context
    ) {
        CoreLogic::InputTextRun math_base_style = paragraph_base_run_style;
        if (!package_context.default_math_font_family.empty()) {
            math_base_style.font_family = package_context.default_math_font_family;
        } else {
            math_base_style.font_family = "STIX Two Math";
        }
        return math_base_style;
    }

    OmmlSyntaxNode parseOmmlRunNode(
        pugi::xml_node math_run_node,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const CoreLogic::InputTextRun& math_base_run_style,
        bool force_upright_text
    ) {
        OmmlSyntaxNode run_syntax_node;
        run_syntax_node.category = OmmlNodeCategory::Run;

        bool has_explicit_math_style = false;
        std::string explicit_math_style_value = "";
        std::string math_script_variant = "";
        bool is_normal_text_mode = force_upright_text;
        pugi::xml_node word_run_properties_node;

        for (pugi::xml_node child_node = math_run_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalTagName(child_node.name()) != "rPr") {
                continue;
            }

            const std::string qualified_name = child_node.name();
            const bool is_math_run_properties =
                (qualified_name == "m:rPr") ||
                static_cast<bool>(findDirectChildByLocalTagName(child_node, "sty")) ||
                static_cast<bool>(findDirectChildByLocalTagName(child_node, "nor")) ||
                static_cast<bool>(findDirectChildByLocalTagName(child_node, "scr"));

            if (is_math_run_properties) {
                if (findDirectChildByLocalTagName(child_node, "nor")) {
                    is_normal_text_mode = true;
                }
                pugi::xml_node style_tag_node = findDirectChildByLocalTagName(child_node, "sty");
                if (style_tag_node) {
                    has_explicit_math_style = true;
                    explicit_math_style_value = convertAsciiLowercase(
                        readOmmlAttributeValue(style_tag_node, "val", "")
                    );
                }
                pugi::xml_node script_tag_node = findDirectChildByLocalTagName(child_node, "scr");
                if (script_tag_node) {
                    math_script_variant = convertAsciiLowercase(
                        readOmmlAttributeValue(script_tag_node, "val", "")
                    );
                }
            } else {
                word_run_properties_node = child_node;
            }
        }

        // Chữ thường (<m:nor/>) kế thừa phông văn bản của đoạn để giữ nguyên dấu tiếng Việt;
        // ký hiệu toán dùng phông toán từ <m:mathFont> hoặc STIX Two Math.
        CoreLogic::InputTextRun resolved_run = is_normal_text_mode
            ? paragraph_base_run_style
            : math_base_run_style;

        if (word_run_properties_node) {
            pugi::xml_node character_style_node = findDirectChildByLocalTagName(word_run_properties_node, "rStyle");
            if (character_style_node) {
                const std::string style_id = readOmmlAttributeValue(character_style_node, "val", "");
                if (!style_id.empty()) {
                    styles_definition.applyCharacterStyleBase(resolved_run, style_id);
                }
            }
            parseRunProperties(word_run_properties_node, resolved_run, styles_definition.themeFonts());
        }

        std::string accumulated_text;
        for (pugi::xml_node child_node = math_run_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalTagName(child_node.name()) == "t") {
                accumulated_text += child_node.text().as_string();
            }
        }

        const LegacySymbolNormalizationResult normalized_result =
            normalize_legacy_symbol_utf8_text(accumulated_text, resolved_run.font_family);
        accumulated_text = normalized_result.normalized_utf8_text;
        if (normalized_result.did_remap_any_symbol) {
            resolved_run.font_family = math_base_run_style.font_family;
        }

        bool resolved_bold = resolved_run.is_bold;
        bool resolved_italic = resolved_run.is_italic;

        if (has_explicit_math_style) {
            if (explicit_math_style_value == "p") {
                resolved_bold = false;
                resolved_italic = false;
            } else if (explicit_math_style_value == "b") {
                resolved_bold = true;
                resolved_italic = false;
            } else if (explicit_math_style_value == "i") {
                resolved_bold = false;
                resolved_italic = true;
            } else if (explicit_math_style_value == "bi") {
                resolved_bold = true;
                resolved_italic = true;
            }
        } else if (is_normal_text_mode || isKnownMathFunctionIdentifier(accumulated_text)) {
            resolved_italic = false;
        } else if (!math_script_variant.empty() && math_script_variant != "roman") {
            resolved_italic = false;
        } else if (containsAsciiAlphabeticCharacter(accumulated_text)) {
            resolved_italic = true;
        }

        accumulated_text = applyMathematicalScriptAlphabet(
            accumulated_text,
            math_script_variant,
            resolved_bold,
            resolved_italic
        );

        run_syntax_node.text_content = std::move(accumulated_text);
        run_syntax_node.font_family = resolved_run.font_family;
        run_syntax_node.font_size_in_points = resolved_run.font_size;
        run_syntax_node.is_bold = resolved_bold;
        run_syntax_node.is_italic = resolved_italic;
        run_syntax_node.text_color = resolved_run.text_color;
        return run_syntax_node;
    }

    OmmlSyntaxNode parseOmmlContainerSequence(
        pugi::xml_node container_node,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const CoreLogic::InputTextRun& math_base_run_style,
        const DocxPackageContext& package_context,
        bool force_upright_text
    );

    OmmlSyntaxNode parseOmmlElementNode(
        pugi::xml_node element_node,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const CoreLogic::InputTextRun& math_base_run_style,
        const DocxPackageContext& package_context,
        bool force_upright_text
    ) {
        const std::string local_name = getLocalTagName(element_node.name());

        if (local_name == "r") {
            return parseOmmlRunNode(
                element_node,
                styles_definition,
                paragraph_base_run_style,
                math_base_run_style,
                force_upright_text
            );
        }

        if (local_name == "f") {
            OmmlSyntaxNode fraction_node;
            fraction_node.category = OmmlNodeCategory::Fraction;
            pugi::xml_node fraction_properties = findDirectChildByLocalTagName(element_node, "fPr");
            fraction_node.layout_variant = readOmmlStringProperty(fraction_properties, "type", "bar");

            pugi::xml_node numerator_node = findDirectChildByLocalTagName(element_node, "num");
            pugi::xml_node denominator_node = findDirectChildByLocalTagName(element_node, "den");
            fraction_node.children.push_back(parseOmmlContainerSequence(
                numerator_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            fraction_node.children.push_back(parseOmmlContainerSequence(
                denominator_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return fraction_node;
        }

        if (local_name == "sSup") {
            OmmlSyntaxNode superscript_node;
            superscript_node.category = OmmlNodeCategory::Superscript;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node sup_node = findDirectChildByLocalTagName(element_node, "sup");
            superscript_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            superscript_node.children.push_back(parseOmmlContainerSequence(
                sup_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return superscript_node;
        }

        if (local_name == "sSub") {
            OmmlSyntaxNode subscript_node;
            subscript_node.category = OmmlNodeCategory::Subscript;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node sub_node = findDirectChildByLocalTagName(element_node, "sub");
            subscript_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            subscript_node.children.push_back(parseOmmlContainerSequence(
                sub_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return subscript_node;
        }

        if (local_name == "sSubSup") {
            OmmlSyntaxNode sub_sup_node;
            sub_sup_node.category = OmmlNodeCategory::SubSuperscript;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node sub_node = findDirectChildByLocalTagName(element_node, "sub");
            pugi::xml_node sup_node = findDirectChildByLocalTagName(element_node, "sup");
            sub_sup_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            sub_sup_node.children.push_back(parseOmmlContainerSequence(
                sub_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            sub_sup_node.children.push_back(parseOmmlContainerSequence(
                sup_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return sub_sup_node;
        }

        if (local_name == "sPre") {
            OmmlSyntaxNode pre_script_node;
            pre_script_node.category = OmmlNodeCategory::PreSubSuperscript;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node sub_node = findDirectChildByLocalTagName(element_node, "sub");
            pugi::xml_node sup_node = findDirectChildByLocalTagName(element_node, "sup");
            pre_script_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            pre_script_node.children.push_back(parseOmmlContainerSequence(
                sub_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            pre_script_node.children.push_back(parseOmmlContainerSequence(
                sup_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return pre_script_node;
        }

        if (local_name == "rad") {
            OmmlSyntaxNode radical_node;
            radical_node.category = OmmlNodeCategory::Radical;
            pugi::xml_node radical_properties = findDirectChildByLocalTagName(element_node, "radPr");
            radical_node.hide_first_auxiliary = readOmmlBooleanAttribute(radical_properties, "degHide", false);

            pugi::xml_node degree_node = findDirectChildByLocalTagName(element_node, "deg");
            pugi::xml_node radicand_node = findDirectChildByLocalTagName(element_node, "e");
            radical_node.children.push_back(parseOmmlContainerSequence(
                radicand_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            radical_node.children.push_back(parseOmmlContainerSequence(
                degree_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return radical_node;
        }

        if (local_name == "nary") {
            OmmlSyntaxNode nary_node;
            nary_node.category = OmmlNodeCategory::NaryOperator;
            pugi::xml_node nary_properties = findDirectChildByLocalTagName(element_node, "naryPr");
            nary_node.primary_symbol = readOmmlStringProperty(nary_properties, "chr", "\xE2\x88\xAB"); // ∫
            const bool is_integral_symbol =
                (nary_node.primary_symbol == "\xE2\x88\xAB" || // ∫
                 nary_node.primary_symbol == "\xE2\x88\xAC" || // ∬
                 nary_node.primary_symbol == "\xE2\x88\xAD" || // ∭
                 nary_node.primary_symbol == "\xE2\x88\xAE");  // ∮
            const std::string document_default_limit_location = is_integral_symbol
                ? package_context.integral_limit_location
                : package_context.nary_limit_location;
            nary_node.layout_variant = readOmmlStringProperty(
                nary_properties,
                "limLoc",
                document_default_limit_location
            );
            nary_node.hide_first_auxiliary = readOmmlBooleanAttribute(nary_properties, "subHide", false);
            nary_node.hide_second_auxiliary = readOmmlBooleanAttribute(nary_properties, "supHide", false);

            pugi::xml_node sub_node = findDirectChildByLocalTagName(element_node, "sub");
            pugi::xml_node sup_node = findDirectChildByLocalTagName(element_node, "sup");
            pugi::xml_node operand_node = findDirectChildByLocalTagName(element_node, "e");
            nary_node.children.push_back(parseOmmlContainerSequence(
                operand_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            nary_node.children.push_back(parseOmmlContainerSequence(
                sub_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            nary_node.children.push_back(parseOmmlContainerSequence(
                sup_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return nary_node;
        }

        if (local_name == "d") {
            OmmlSyntaxNode delimiter_node;
            delimiter_node.category = OmmlNodeCategory::Delimiter;
            pugi::xml_node delimiter_properties = findDirectChildByLocalTagName(element_node, "dPr");
            delimiter_node.primary_symbol = readOmmlStringProperty(delimiter_properties, "begChr", "(");
            delimiter_node.secondary_symbol = readOmmlStringProperty(delimiter_properties, "endChr", ")");
            delimiter_node.tertiary_symbol = readOmmlStringProperty(delimiter_properties, "sepChr", "|");
            const bool allow_grow = readOmmlBooleanAttribute(delimiter_properties, "grow", true);
            const std::string shape_mode = readOmmlStringProperty(delimiter_properties, "shp", "centered");
            delimiter_node.layout_variant = (allow_grow ? "grow:" : "nogrow:") + shape_mode;

            for (pugi::xml_node child_node = element_node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                if (getLocalTagName(child_node.name()) == "e") {
                    delimiter_node.children.push_back(parseOmmlContainerSequence(
                        child_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
                    ));
                }
            }
            return delimiter_node;
        }

        if (local_name == "m") {
            OmmlSyntaxNode matrix_node;
            matrix_node.category = OmmlNodeCategory::Matrix;
            pugi::xml_node matrix_properties = findDirectChildByLocalTagName(element_node, "mPr");
            if (matrix_properties) {
                pugi::xml_node columns_node = findDirectChildByLocalTagName(matrix_properties, "mcs");
                if (columns_node) {
                    std::string column_alignments;
                    for (pugi::xml_node mc_node = columns_node.first_child();
                         mc_node;
                         mc_node = mc_node.next_sibling()) {
                        if (getLocalTagName(mc_node.name()) != "mc") {
                            continue;
                        }
                        pugi::xml_node mc_pr = findDirectChildByLocalTagName(mc_node, "mcPr");
                        const std::string jc_val = readOmmlStringProperty(mc_pr, "mcJc", "center");
                        const std::string count_str = readOmmlStringProperty(mc_pr, "count", "1");
                        int repeat_count = 1;
                        try {
                            repeat_count = std::max(1, std::stoi(count_str));
                        } catch (...) {
                            repeat_count = 1;
                        }
                        const char code = (jc_val == "left") ? 'L' : ((jc_val == "right") ? 'R' : 'C');
                        column_alignments.append(static_cast<std::size_t>(repeat_count), code);
                    }
                    matrix_node.tertiary_symbol = column_alignments;
                }
            }

            for (pugi::xml_node row_node = element_node.first_child();
                 row_node;
                 row_node = row_node.next_sibling()) {
                if (getLocalTagName(row_node.name()) != "mr") {
                    continue;
                }
                std::vector<OmmlSyntaxNode> parsed_row_cells;
                for (pugi::xml_node cell_node = row_node.first_child();
                     cell_node;
                     cell_node = cell_node.next_sibling()) {
                    if (getLocalTagName(cell_node.name()) == "e") {
                        parsed_row_cells.push_back(parseOmmlContainerSequence(
                            cell_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
                        ));
                    }
                }
                if (!parsed_row_cells.empty()) {
                    matrix_node.matrix_rows.push_back(std::move(parsed_row_cells));
                }
            }
            return matrix_node;
        }

        if (local_name == "eqArr") {
            OmmlSyntaxNode equation_array_node;
            equation_array_node.category = OmmlNodeCategory::Matrix;
            equation_array_node.layout_variant = "eqArr";
            equation_array_node.tertiary_symbol = "L";
            for (pugi::xml_node child_node = element_node.first_child();
                 child_node;
                 child_node = child_node.next_sibling()) {
                if (getLocalTagName(child_node.name()) == "e") {
                    std::vector<OmmlSyntaxNode> single_cell_row;
                    single_cell_row.push_back(parseOmmlContainerSequence(
                        child_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
                    ));
                    equation_array_node.matrix_rows.push_back(std::move(single_cell_row));
                }
            }
            return equation_array_node;
        }

        if (local_name == "acc") {
            OmmlSyntaxNode accent_node;
            accent_node.category = OmmlNodeCategory::Accent;
            pugi::xml_node accent_properties = findDirectChildByLocalTagName(element_node, "accPr");
            accent_node.primary_symbol = readOmmlStringProperty(accent_properties, "chr", "\xCC\x82");
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            accent_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return accent_node;
        }

        if (local_name == "bar") {
            OmmlSyntaxNode bar_node;
            bar_node.category = OmmlNodeCategory::Bar;
            pugi::xml_node bar_properties = findDirectChildByLocalTagName(element_node, "barPr");
            bar_node.layout_variant = readOmmlStringProperty(bar_properties, "pos", "top");
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            bar_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return bar_node;
        }

        if (local_name == "func") {
            OmmlSyntaxNode function_node;
            function_node.category = OmmlNodeCategory::FunctionApplication;
            pugi::xml_node function_name_node = findDirectChildByLocalTagName(element_node, "fName");
            pugi::xml_node argument_node = findDirectChildByLocalTagName(element_node, "e");
            function_node.children.push_back(parseOmmlContainerSequence(
                function_name_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, true
            ));
            function_node.children.push_back(parseOmmlContainerSequence(
                argument_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return function_node;
        }

        if (local_name == "limLow") {
            OmmlSyntaxNode lower_limit_node;
            lower_limit_node.category = OmmlNodeCategory::LowerLimit;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node limit_node = findDirectChildByLocalTagName(element_node, "lim");
            lower_limit_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            lower_limit_node.children.push_back(parseOmmlContainerSequence(
                limit_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return lower_limit_node;
        }

        if (local_name == "limUpp") {
            OmmlSyntaxNode upper_limit_node;
            upper_limit_node.category = OmmlNodeCategory::UpperLimit;
            pugi::xml_node base_node = findDirectChildByLocalTagName(element_node, "e");
            pugi::xml_node limit_node = findDirectChildByLocalTagName(element_node, "lim");
            upper_limit_node.children.push_back(parseOmmlContainerSequence(
                base_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            upper_limit_node.children.push_back(parseOmmlContainerSequence(
                limit_node, styles_definition, paragraph_base_run_style, math_base_run_style, package_context, force_upright_text
            ));
            return upper_limit_node;
        }

        return parseOmmlContainerSequence(
            element_node,
            styles_definition,
            paragraph_base_run_style,
            math_base_run_style,
            package_context,
            force_upright_text
        );
    }

    OmmlSyntaxNode parseOmmlContainerSequence(
        pugi::xml_node container_node,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const CoreLogic::InputTextRun& math_base_run_style,
        const DocxPackageContext& package_context,
        bool force_upright_text
    ) {
        OmmlSyntaxNode sequence_node;
        sequence_node.category = OmmlNodeCategory::Sequence;
        if (!container_node) {
            return sequence_node;
        }

        for (pugi::xml_node child_node = container_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            const std::string local_name = getLocalTagName(child_node.name());
            if (local_name == "oMathPr" || local_name == "oMathParaPr" ||
                local_name == "fPr" || local_name == "rPr" || local_name == "radPr" ||
                local_name == "naryPr" || local_name == "dPr" || local_name == "mPr" ||
                local_name == "accPr" || local_name == "barPr" || local_name == "funcPr" ||
                local_name == "sSupPr" || local_name == "sSubPr" || local_name == "sSubSupPr" ||
                local_name == "sPrePr" || local_name == "limLowPr" || local_name == "limUppPr" ||
                local_name == "boxPr" || local_name == "borderBoxPr" || local_name == "phantPr" ||
                local_name == "groupChrPr" || local_name == "eqArrPr" || local_name == "ctrlPr") {
                continue;
            }
            OmmlSyntaxNode parsed_child = parseOmmlElementNode(
                child_node,
                styles_definition,
                paragraph_base_run_style,
                math_base_run_style,
                package_context,
                force_upright_text
            );
            if (parsed_child.category == OmmlNodeCategory::Sequence) {
                for (OmmlSyntaxNode& flattened_grandchild : parsed_child.children) {
                    sequence_node.children.push_back(std::move(flattened_grandchild));
                }
            } else {
                sequence_node.children.push_back(std::move(parsed_child));
            }
        }
        return sequence_node;
    }

    float findPrimaryMathFontSizeInPoints(const OmmlSyntaxNode& syntax_node) {
        if (syntax_node.category == OmmlNodeCategory::Run && syntax_node.font_size_in_points > 0.0f) {
            return syntax_node.font_size_in_points;
        }
        for (const OmmlSyntaxNode& child_node : syntax_node.children) {
            const float child_font_size = findPrimaryMathFontSizeInPoints(child_node);
            if (child_font_size > 0.0f) {
                return child_font_size;
            }
        }
        for (const std::vector<OmmlSyntaxNode>& row_cells : syntax_node.matrix_rows) {
            for (const OmmlSyntaxNode& cell_node : row_cells) {
                const float cell_font_size = findPrimaryMathFontSizeInPoints(cell_node);
                if (cell_font_size > 0.0f) {
                    return cell_font_size;
                }
            }
        }
        return 0.0f;
    }

    void appendLengthPrefixedString(const std::string& value, std::string& output_stream) {
        output_stream += std::to_string(value.size());
        output_stream.push_back(':');
        output_stream += value;
        output_stream.push_back(';');
    }

    void serializeSyntaxNodeRecursive(const OmmlSyntaxNode& syntax_node, std::string& output_stream) {
        output_stream += "N|";
        output_stream += std::to_string(static_cast<int>(syntax_node.category));
        output_stream.push_back('|');
        appendLengthPrefixedString(syntax_node.text_content, output_stream);
        appendLengthPrefixedString(syntax_node.font_family, output_stream);
        appendLengthPrefixedString(std::to_string(syntax_node.font_size_in_points), output_stream);
        output_stream += (syntax_node.is_bold ? "1|" : "0|");
        output_stream += (syntax_node.is_italic ? "1|" : "0|");
        appendLengthPrefixedString(syntax_node.text_color, output_stream);
        appendLengthPrefixedString(syntax_node.primary_symbol, output_stream);
        appendLengthPrefixedString(syntax_node.secondary_symbol, output_stream);
        appendLengthPrefixedString(syntax_node.tertiary_symbol, output_stream);
        appendLengthPrefixedString(syntax_node.layout_variant, output_stream);
        output_stream += (syntax_node.hide_first_auxiliary ? "1|" : "0|");
        output_stream += (syntax_node.hide_second_auxiliary ? "1|" : "0|");

        output_stream += std::to_string(syntax_node.children.size());
        output_stream.push_back('|');
        for (const OmmlSyntaxNode& child_node : syntax_node.children) {
            serializeSyntaxNodeRecursive(child_node, output_stream);
        }

        output_stream += std::to_string(syntax_node.matrix_rows.size());
        output_stream.push_back('|');
        for (const std::vector<OmmlSyntaxNode>& row_cells : syntax_node.matrix_rows) {
            output_stream += std::to_string(row_cells.size());
            output_stream.push_back('|');
            for (const OmmlSyntaxNode& cell_node : row_cells) {
                serializeSyntaxNodeRecursive(cell_node, output_stream);
            }
        }
    }

    std::string buildPlainTextFallbackRecursive(const OmmlSyntaxNode& syntax_node) {
        switch (syntax_node.category) {
            case OmmlNodeCategory::Run:
                return syntax_node.text_content;
            case OmmlNodeCategory::Fraction:
                if (syntax_node.children.size() >= 2) {
                    return "(" + buildPlainTextFallbackRecursive(syntax_node.children[0]) + ")/(" +
                           buildPlainTextFallbackRecursive(syntax_node.children[1]) + ")";
                }
                break;
            case OmmlNodeCategory::Superscript:
                if (syntax_node.children.size() >= 2) {
                    return buildPlainTextFallbackRecursive(syntax_node.children[0]) + "^" +
                           buildPlainTextFallbackRecursive(syntax_node.children[1]);
                }
                break;
            case OmmlNodeCategory::Subscript:
                if (syntax_node.children.size() >= 2) {
                    return buildPlainTextFallbackRecursive(syntax_node.children[0]) + "_" +
                           buildPlainTextFallbackRecursive(syntax_node.children[1]);
                }
                break;
            case OmmlNodeCategory::Radical:
                if (!syntax_node.children.empty()) {
                    return "\xE2\x88\x9A(" + buildPlainTextFallbackRecursive(syntax_node.children[0]) + ")";
                }
                break;
            default:
                break;
        }

        std::string combined_text;
        for (const OmmlSyntaxNode& child_node : syntax_node.children) {
            combined_text += buildPlainTextFallbackRecursive(child_node);
        }
        for (const std::vector<OmmlSyntaxNode>& row_cells : syntax_node.matrix_rows) {
            for (std::size_t cell_index = 0; cell_index < row_cells.size(); ++cell_index) {
                if (cell_index > 0) {
                    combined_text += " ";
                }
                combined_text += buildPlainTextFallbackRecursive(row_cells[cell_index]);
            }
        }
        return combined_text;
    }

    CoreLogic::InputTextRun buildEncodedMathRun(
        pugi::xml_node omath_xml_node,
        const StylesDefinition& styles_definition,
        const CoreLogic::InputTextRun& paragraph_base_run_style,
        const DocxPackageContext& package_context,
        bool is_display_math,
        const std::string& display_alignment,
        CoreLogic::DynamicFieldType inherited_field_type,
        const std::string& inherited_field_instruction
    ) {
        const CoreLogic::InputTextRun math_base_style =
            buildDefaultMathRunStyle(paragraph_base_run_style, package_context);

        const OmmlSyntaxNode root_syntax_node = parseOmmlContainerSequence(
            omath_xml_node,
            styles_definition,
            paragraph_base_run_style,
            math_base_style,
            package_context,
            false
        );

        std::string serialized_ast;
        serializeSyntaxNodeRecursive(root_syntax_node, serialized_ast);

        std::string fallback_plain_text = buildPlainTextFallbackRecursive(root_syntax_node);
        if (fallback_plain_text.empty()) {
            fallback_plain_text = " ";
        }

        CoreLogic::InputTextRun encoded_run = math_base_style;
        const float resolved_math_font_size = findPrimaryMathFontSizeInPoints(root_syntax_node);
        if (resolved_math_font_size > 0.0f) {
            encoded_run.font_size = resolved_math_font_size;
        }
        encoded_run.text_content = std::move(fallback_plain_text);
        encoded_run.dynamic_field_type = inherited_field_type;
        if (inherited_field_type != CoreLogic::DynamicFieldType::None) {
            encoded_run.dynamic_field_instruction = inherited_field_instruction;
        }
        encoded_run.extension_attributes["is_omml_math"] = true;
        encoded_run.extension_attributes["is_omml_display_math"] = is_display_math;
        encoded_run.extension_attributes["omml_display_alignment"] = display_alignment;
        encoded_run.extension_attributes["omml_serialized_ast"] = std::move(serialized_ast);
        if (!paragraph_base_run_style.font_family.empty()) {
            encoded_run.extension_attributes["omml_paragraph_font_family"] =
                paragraph_base_run_style.font_family;
        }
        return encoded_run;
    }

} // namespace

void appendOmmlMathParagraphRuns(
    pugi::xml_node math_paragraph_xml_node,
    ParagraphExtraction& target_extraction,
    const StylesDefinition& styles_definition,
    const CoreLogic::InputTextRun& paragraph_base_run_style,
    const DocxPackageContext& package_context,
    std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment,
    CoreLogic::DynamicFieldType inherited_field_type,
    const std::string& inherited_field_instruction
) {
    if (!math_paragraph_xml_node) {
        return;
    }

    // Thứ tự chuẩn ECMA-376: <m:oMathParaPr><m:jc> -> <w:pPr><w:jc> -> <m:defJc> trong settings.xml
    std::string raw_justification = "";
    pugi::xml_node math_paragraph_properties =
        findDirectChildByLocalTagName(math_paragraph_xml_node, "oMathParaPr");
    if (math_paragraph_properties) {
        raw_justification = readOmmlStringProperty(math_paragraph_properties, "jc", "");
    }
    if (raw_justification.empty() && explicit_paragraph_alignment.has_value()) {
        raw_justification = mapAlignmentEnumToJustificationToken(*explicit_paragraph_alignment);
    }
    if (raw_justification.empty()) {
        raw_justification = package_context.default_math_justification;
    }
    const std::string resolved_alignment = normalizeMathJustificationToken(raw_justification);

    for (pugi::xml_node child_node = math_paragraph_xml_node.first_child();
         child_node;
         child_node = child_node.next_sibling()) {
        if (getLocalTagName(child_node.name()) == "oMath") {
            target_extraction.text_runs.push_back(buildEncodedMathRun(
                child_node,
                styles_definition,
                paragraph_base_run_style,
                package_context,
                true,
                resolved_alignment,
                inherited_field_type,
                inherited_field_instruction
            ));
        }
    }
}

void appendOmmlInlineMathRun(
    pugi::xml_node inline_math_xml_node,
    ParagraphExtraction& target_extraction,
    const StylesDefinition& styles_definition,
    const CoreLogic::InputTextRun& paragraph_base_run_style,
    const DocxPackageContext& package_context,
    CoreLogic::DynamicFieldType inherited_field_type,
    const std::string& inherited_field_instruction
) {
    if (!inline_math_xml_node) {
        return;
    }

    target_extraction.text_runs.push_back(buildEncodedMathRun(
        inline_math_xml_node,
        styles_definition,
        paragraph_base_run_style,
        package_context,
        false,
        "",
        inherited_field_type,
        inherited_field_instruction
    ));
}

void finalizeOmmlParagraphRuns(
    ParagraphExtraction& target_extraction,
    const DocxPackageContext& package_context,
    std::optional<CoreLogic::ParagraphFormat::AlignmentType> explicit_paragraph_alignment
) {
    if (target_extraction.text_runs.empty() || !target_extraction.images.empty()) {
        return;
    }

    bool has_any_math_run = false;
    for (const CoreLogic::InputTextRun& text_run : target_extraction.text_runs) {
        const auto math_flag_iterator = text_run.extension_attributes.find("is_omml_math");
        const bool is_math_run =
            (math_flag_iterator != text_run.extension_attributes.end()) &&
            std::holds_alternative<bool>(math_flag_iterator->second) &&
            std::get<bool>(math_flag_iterator->second);

        if (is_math_run) {
            has_any_math_run = true;
            continue;
        }

        for (unsigned char byte_value : text_run.text_content) {
            if (byte_value != ' ' && byte_value != '\t' && byte_value != '\n' && byte_value != '\r') {
                return;
            }
        }
    }

    if (!has_any_math_run) {
        return;
    }

    // Đoạn văn chỉ chứa công thức (không có chữ/ảnh đi kèm):
    // dùng căn lề tường minh <w:pPr><w:jc> nếu có, nếu không thì dùng <m:defJc> của tài liệu.
    const std::string resolved_alignment = explicit_paragraph_alignment.has_value()
        ? mapAlignmentEnumToJustificationToken(*explicit_paragraph_alignment)
        : normalizeMathJustificationToken(package_context.default_math_justification);

    for (CoreLogic::InputTextRun& text_run : target_extraction.text_runs) {
        const auto math_flag_iterator = text_run.extension_attributes.find("is_omml_math");
        const bool is_math_run =
            (math_flag_iterator != text_run.extension_attributes.end()) &&
            std::holds_alternative<bool>(math_flag_iterator->second) &&
            std::get<bool>(math_flag_iterator->second);

        if (!is_math_run) {
            continue;
        }

        const auto display_flag_iterator = text_run.extension_attributes.find("is_omml_display_math");
        const bool already_display_math =
            (display_flag_iterator != text_run.extension_attributes.end()) &&
            std::holds_alternative<bool>(display_flag_iterator->second) &&
            std::get<bool>(display_flag_iterator->second);

        if (!already_display_math) {
            text_run.extension_attributes["is_omml_display_math"] = true;
            text_run.extension_attributes["omml_display_alignment"] = resolved_alignment;
        }
    }
}

} // namespace internal
} // namespace DocumentReaders