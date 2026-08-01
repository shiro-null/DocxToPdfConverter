#include "writers/d2p/PdfWriter.h"
#include "core/d2p/DocumentData.h"
#include "writers/d2p/IDocumentWriter.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace CoreLogic;

namespace DocumentWriters {

    namespace {
        std::string escape_pdf_text(const std::string& input_text) {
            std::string escaped_text;
            escaped_text.reserve(input_text.size() * 2);

            for (char current_character : input_text) {
                if (current_character == '\\' || current_character == '(' || current_character == ')') {
                    escaped_text.push_back('\\');
                }
                escaped_text.push_back(current_character);
            }

            return escaped_text;
        }

        std::string format_float(float value) {
            std::ostringstream stream;
            stream << std::fixed << std::setprecision(2) << value;
            return stream.str();
        }

        float normalize_page_dimension(float value) {
            return std::isfinite(value) && value > 0.0f ? value : 595.28f;
        }

        float normalized_font_size_for_pdf(float value) {
            if (!std::isfinite(value) || value <= 0.0f) {
                return 12.0f;
            }
            return value;
        }

        float normalized_thickness_for_pdf(float value) {
            if (!std::isfinite(value) || value <= 0.0f) {
                return 1.0f;
            }
            return value;
        }

        float transform_coordinate_y_to_pdf(float coordinate_y, float page_height) {
            if (!std::isfinite(coordinate_y) || !std::isfinite(page_height) || page_height <= 0.0f) {
                return 0.0f;
            }

            return page_height - coordinate_y;
        }

        std::string select_font_resource_name(const OutputTextBlock& text_block) {
            if (text_block.is_bold && text_block.is_italic) {
                return "/F4";
            }

            if (text_block.is_bold) {
                return "/F2";
            }

            if (text_block.is_italic) {
                return "/F3";
            }

            return "/F1";
        }

        std::string build_text_content_stream(const OutputPage& page) {
            std::ostringstream content_stream;

            const float page_height = normalize_page_dimension(page.page_height_in_points);
            const float page_width = normalize_page_dimension(page.page_width_in_points);

            for (const auto& line_block : page.line_blocks) {
                if (!std::isfinite(line_block.start_coordinate_x) ||
                    !std::isfinite(line_block.start_coordinate_y) ||
                    !std::isfinite(line_block.end_coordinate_x) ||
                    !std::isfinite(line_block.end_coordinate_y)) {
                    continue;
                }

                content_stream << format_float(normalized_thickness_for_pdf(line_block.line_thickness)) << " w\n";
                content_stream << format_float(line_block.start_coordinate_x) << " "
                               << format_float(transform_coordinate_y_to_pdf(line_block.start_coordinate_y, page_height)) << " m\n";
                content_stream << format_float(line_block.end_coordinate_x) << " "
                               << format_float(transform_coordinate_y_to_pdf(line_block.end_coordinate_y, page_height)) << " l S\n";

                (void)page_width;
            }

            for (const auto& text_block : page.text_blocks) {
                if (!std::isfinite(text_block.coordinate_x) ||
                    !std::isfinite(text_block.coordinate_y) ||
                    !std::isfinite(text_block.font_size)) {
                    continue;
                }

                if (text_block.text_content.empty()) {
                    continue;
                }

                const std::string font_resource_name = select_font_resource_name(text_block);
                const std::string escaped_text = escape_pdf_text(text_block.text_content);

                content_stream << "BT\n";
                content_stream << font_resource_name << " " << format_float(normalized_font_size_for_pdf(text_block.font_size)) << " Tf\n";
                content_stream << "1 0 0 1 " << format_float(text_block.coordinate_x) << " "
                               << format_float(transform_coordinate_y_to_pdf(text_block.coordinate_y, page_height)) << " Tm\n";
                content_stream << "(" << escaped_text << ") Tj\n";
                content_stream << "ET\n";
            }

            if (!page.image_blocks.empty()) {
                content_stream << "% Image blocks are not embedded yet\n";
            }

            return content_stream.str();
        }

        void append_object(std::ostringstream& pdf_stream, std::vector<long long>& offsets, int object_number, const std::string& object_body) {
            offsets[object_number] = static_cast<long long>(pdf_stream.tellp());
            pdf_stream << object_number << " 0 obj\n" << object_body << "\nendobj\n";
        }
    }

    PoDoFo::PdfFont* PdfWriter::getOrCreateFont(PoDoFo::PdfMemDocument&, const std::string&, bool, bool) {
        return nullptr;
    }

    bool PdfWriter::isValidCoordinate(float value) const {
        return std::isfinite(value);
    }

    float PdfWriter::normalizedFontSize(float value) const {
        if (!std::isfinite(value) || value <= 0.0f) {
            return 12.0f;
        }
        return value;
    }

    float PdfWriter::normalizedThickness(float value) const {
        if (!std::isfinite(value) || value <= 0.0f) {
            return 1.0f;
        }
        return value;
    }

    bool PdfWriter::write(const DocumentDataOutput& document_data_output, const std::string& output_file_path) {
        try {
            if (output_file_path.empty()) {
                std::cerr << "[PdfWriter] Error: Output path is empty.\n";
                return false;
            }

            std::filesystem::path pdf_path(output_file_path);
            if (pdf_path.has_parent_path()) {
                std::error_code directory_error;
                std::filesystem::create_directories(pdf_path.parent_path(), directory_error);
                if (directory_error) {
                    std::cerr << "[PdfWriter] Error: Cannot create output directory: "
                              << pdf_path.parent_path() << "\n";
                    return false;
                }
            }

            std::vector<OutputPage> pages_to_write = document_data_output.output_pages;
            if (pages_to_write.empty()) {
                std::cerr << "[PdfWriter] Warning: No pages to render, creating a blank PDF page.\n";
                pages_to_write.push_back(OutputPage());
            }

            std::ostringstream pdf_stream;
            pdf_stream << "%PDF-1.4\n";

            const int catalog_object_number = 1;
            const int pages_object_number = 2;
            const int font_regular_object_number = 3;
            const int font_bold_object_number = 4;
            const int font_italic_object_number = 5;
            const int font_bold_italic_object_number = 6;
            const int first_page_object_number = 7;
            const int total_object_count = first_page_object_number + static_cast<int>(pages_to_write.size()) * 2;

            std::vector<long long> offsets(total_object_count + 1, 0);

            append_object(pdf_stream, offsets, catalog_object_number, "<< /Type /Catalog /Pages 2 0 R >>");
            append_object(pdf_stream, offsets, font_regular_object_number, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
            append_object(pdf_stream, offsets, font_bold_object_number, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>");
            append_object(pdf_stream, offsets, font_italic_object_number, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Oblique >>");
            append_object(pdf_stream, offsets, font_bold_italic_object_number, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-BoldOblique >>");

            for (std::size_t page_index = 0; page_index < pages_to_write.size(); ++page_index) {
                const OutputPage& current_page = pages_to_write[page_index];
                const int page_object_number = first_page_object_number + static_cast<int>(page_index) * 2;
                const int content_object_number = page_object_number + 1;

                std::ostringstream page_object_body;
                page_object_body << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 "
                                 << format_float(current_page.page_width_in_points) << " "
                                 << format_float(current_page.page_height_in_points) << "] "
                                 << "/Resources << /Font << /F1 3 0 R /F2 4 0 R /F3 5 0 R /F4 6 0 R >> >> "
                                 << "/Contents " << content_object_number << " 0 R >>";
                append_object(pdf_stream, offsets, page_object_number, page_object_body.str());

                const std::string content_stream_body = build_text_content_stream(current_page);
                std::ostringstream content_object_body;
                content_object_body << "<< /Length " << content_stream_body.size() << " >>\nstream\n"
                                    << content_stream_body << "endstream";
                append_object(pdf_stream, offsets, content_object_number, content_object_body.str());
            }

            offsets[pages_object_number] = static_cast<long long>(pdf_stream.tellp());
            pdf_stream << pages_object_number << " 0 obj\n<< /Type /Pages /Count " << pages_to_write.size() << " /Kids [";

            for (std::size_t page_index = 0; page_index < pages_to_write.size(); ++page_index) {
                const int page_object_number = first_page_object_number + static_cast<int>(page_index) * 2;
                pdf_stream << page_object_number << " 0 R ";
            }

            pdf_stream << "] >>\nendobj\n";

            const long long xref_offset = static_cast<long long>(pdf_stream.tellp());
            pdf_stream << "xref\n0 " << (total_object_count + 1) << "\n";
            pdf_stream << "0000000000 65535 f \n";

            for (int object_number = 1; object_number <= total_object_count; ++object_number) {
                pdf_stream << std::setw(10) << std::setfill('0') << offsets[object_number] << " 00000 n \n";
            }

            pdf_stream << "trailer\n<< /Size " << (total_object_count + 1) << " /Root 1 0 R >>\n";
            pdf_stream << "startxref\n" << xref_offset << "\n%%EOF\n";

            std::ofstream output_stream(output_file_path, std::ios::binary | std::ios::trunc);
            if (!output_stream) {
                std::cerr << "[PdfWriter] Error: Cannot open output file.\n";
                return false;
            }

            output_stream << pdf_stream.str();
            std::cout << "[PdfWriter] Da hoan thanh ghi file PDF tai: " << output_file_path << "\n";
            return true;
        }
        catch (const std::exception& error) {
            std::cerr << "[PdfWriter] Error: " << error.what() << "\n";
            return false;
        }
    }

} // Kết thúc không gian tên DocumentWriters