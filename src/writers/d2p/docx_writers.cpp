// Phai khai bao du tep tieu de va cac khong gian ten lien quan
#include "writers/d2p/PdfWriter.h"
#include "core/d2p/DocumentData.h"
#include "writers/d2p/IDocumentWriter.h"
#include <iostream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include <cctype>

using namespace PoDoFo;
using namespace std;
using namespace CoreLogic;

// Bọc toàn bộ vào không gian tên của phần ghi tài liệu
namespace DocumentWriters {

    // ============================================================
    // CAC HAM PHU TRO CHUAN HOA DU LIEU
    // ============================================================

    bool PdfWriter::isValidCoordinate(float coordinate_value) const {
        return std::isfinite(coordinate_value);
    }

    float PdfWriter::normalizedFontSize(float font_size_value) const {
        if (!std::isfinite(font_size_value) || font_size_value <= 0.0f) {
            return 12.0f;
        }
        return font_size_value;
    }

    float PdfWriter::normalizedThickness(float line_thickness_value) const {
        if (!std::isfinite(line_thickness_value) || line_thickness_value <= 0.0f) {
            return 1.0f;
        }
        return line_thickness_value;
    }

    // ============================================================
    // QUY DOI TEN FONT TUY Y SANG FONT CHUAN BASE14
    // ============================================================
    // PDF luon co san 14 font chuan (Base14) khong can nhung vao file:
    // Times-Roman/Bold/Italic/BoldItalic, Helvetica(-Bold/-Oblique/-BoldOblique),
    // Courier(-Bold/-Oblique/-BoldOblique), Symbol, ZapfDingbats.
    // Vi DocumentData.h chi luu ten font dang chuoi tu do (vd "Helvetica", "Arial"...),
    // ta quy doi ve font Base14 gan nhat de dam bao luon render duoc chu.
    std::string PdfWriter::resolveBase14FontName(const std::string& font_family_name,
                                                  bool is_bold_format,
                                                  bool is_italic_format) const {
        std::string family_lowercase = font_family_name;
        std::transform(family_lowercase.begin(), family_lowercase.end(),
                        family_lowercase.begin(),
                        [](unsigned char character) { return std::tolower(character); });

        std::string base_family_group;
        if (family_lowercase.find("times") != std::string::npos ||
            family_lowercase.find("serif") != std::string::npos ||
            family_lowercase.find("georgia") != std::string::npos) {
            base_family_group = "Times";
        } else if (family_lowercase.find("courier") != std::string::npos ||
                   family_lowercase.find("mono") != std::string::npos ||
                   family_lowercase.find("consolas") != std::string::npos) {
            base_family_group = "Courier";
        } else {
            // Helvetica, Arial va bat ky font sans-serif nao khac deu quy ve day
            base_family_group = "Helvetica";
        }

        if (base_family_group == "Times") {
            if (is_bold_format && is_italic_format) return "Times-BoldItalic";
            if (is_bold_format) return "Times-Bold";
            if (is_italic_format) return "Times-Italic";
            return "Times-Roman";
        }

        if (base_family_group == "Courier") {
            if (is_bold_format && is_italic_format) return "Courier-BoldOblique";
            if (is_bold_format) return "Courier-Bold";
            if (is_italic_format) return "Courier-Oblique";
            return "Courier";
        }

        // Helvetica
        if (is_bold_format && is_italic_format) return "Helvetica-BoldOblique";
        if (is_bold_format) return "Helvetica-Bold";
        if (is_italic_format) return "Helvetica-Oblique";
        return "Helvetica";
    }

    // ============================================================
    // LAY HOAC TAO FONT (CO CACHE DE TRANH TAO TRUNG LAP)
    // ============================================================
    PdfFont* PdfWriter::getOrCreateFont(PdfMemDocument& pdf_document,
                                         const std::string& font_family_name,
                                         bool is_bold_format,
                                         bool is_italic_format) {
        std::string resolved_base14_name = resolveBase14FontName(font_family_name, is_bold_format, is_italic_format);

        auto cache_iterator = font_cache_by_resolved_name.find(resolved_base14_name);
        if (cache_iterator != font_cache_by_resolved_name.end()) {
            return cache_iterator->second;
        }

        PdfFont* font_pointer = nullptr;
        try {
            PdfStandard14FontType std_font_type = PdfStandard14FontType::Helvetica;
            if (resolved_base14_name == "Times-Roman") {
                std_font_type = PdfStandard14FontType::TimesRoman;
            } else if (resolved_base14_name == "Times-Bold") {
                std_font_type = PdfStandard14FontType::TimesBold;
            } else if (resolved_base14_name == "Times-Italic") {
                std_font_type = PdfStandard14FontType::TimesItalic;
            } else if (resolved_base14_name == "Times-BoldItalic") {
                std_font_type = PdfStandard14FontType::TimesBoldItalic;
            } else if (resolved_base14_name == "Helvetica") {
                std_font_type = PdfStandard14FontType::Helvetica;
            } else if (resolved_base14_name == "Helvetica-Oblique") {
                std_font_type = PdfStandard14FontType::HelveticaOblique;
            } else if (resolved_base14_name == "Helvetica-Bold") {
                std_font_type = PdfStandard14FontType::HelveticaBold;
            } else if (resolved_base14_name == "Helvetica-BoldOblique") {
                std_font_type = PdfStandard14FontType::HelveticaBoldOblique;
            } else if (resolved_base14_name == "Courier") {
                std_font_type = PdfStandard14FontType::Courier;
            } else if (resolved_base14_name == "Courier-Oblique") {
                std_font_type = PdfStandard14FontType::CourierOblique;
            } else if (resolved_base14_name == "Courier-Bold") {
                std_font_type = PdfStandard14FontType::CourierBold;
            } else if (resolved_base14_name == "Courier-BoldOblique") {
                std_font_type = PdfStandard14FontType::CourierBoldOblique;
            }

            font_pointer = &pdf_document.GetFonts().GetStandard14Font(std_font_type);
        } catch (const PdfError&) {
            font_pointer = nullptr;
        }

        if (font_pointer != nullptr) {
            font_cache_by_resolved_name[resolved_base14_name] = font_pointer;
        }

        return font_pointer;
    }

    // ============================================================
    // HAM CHINH: GHI TOAN BO DocumentDataOutput RA FILE PDF THAT
    // ============================================================
    bool PdfWriter::write(const DocumentDataOutput& document_data_output, const std::string& output_file_path) {
        try {
            if (output_file_path.empty()) {
                std::cerr << "[PdfWriter] Error: Output path is empty.\n";
                return false;
            }

            std::filesystem::path output_pdf_path(output_file_path);
            if (output_pdf_path.has_parent_path()) {
                std::error_code directory_error;
                std::filesystem::create_directories(output_pdf_path.parent_path(), directory_error);
                if (directory_error) {
                    std::cerr << "[PdfWriter] Error: Cannot create output directory: "
                              << output_pdf_path.parent_path() << "\n";
                    return false;
                }
            }

            if (document_data_output.output_pages.empty()) {
                std::cerr << "[PdfWriter] Warning: No pages to render, creating a minimal PDF file.\n";
            }

            // Xoa cache font moi lan ghi tai lieu moi, vi PdfFont* chi con hop le
            // trong pham vi cua PdfMemDocument tao ra no.
            font_cache_by_resolved_name.clear();

            PdfMemDocument pdf_document;

            // ============================================================
            // TRUONG HOP KHONG CO TRANG NAO: van tao 1 trang trang A4 de co file PDF hop le
            // ============================================================
            if (document_data_output.output_pages.empty()) {
                Rect blank_page_rect(0.0, 0.0, 595.28, 841.89);
                pdf_document.GetPages().CreatePage(blank_page_rect);
            }

            // ============================================================
            // DUYET QUA TUNG TRANG DA DUOC LAYOUT ENGINE TINH TOAN TOA DO
            // ============================================================
            for (const OutputPage& current_page : document_data_output.output_pages) {

                float page_width = isValidCoordinate(current_page.page_width_in_points)
                                        ? current_page.page_width_in_points
                                        : 595.28f;
                float page_height = isValidCoordinate(current_page.page_height_in_points)
                                         ? current_page.page_height_in_points
                                         : 841.89f;

                Rect current_page_rect(0.0, 0.0, page_width, page_height);
                PdfPage& pdf_page = pdf_document.GetPages().CreatePage(current_page_rect);

                PdfPainter painter;
                painter.SetCanvas(pdf_page);

                // ------------------------------------------------------------
                // 1. VE CAC DUONG KE KHUNG TRUOC (line_blocks) - vi du khung bang bieu
                // ------------------------------------------------------------
                // Luu y he toa do: DocumentDataOutput dung goc toa do o GOC TREN - TRAI
                // (Y tang dan xuong duoi), trong khi PDF dung goc toa do o GOC DUOI - TRAI
                // (Y tang dan len tren). Vi vay can lat truc Y: pdf_y = page_height - input_y.
                // Neu ban thay noi dung bi lech nguoc (tren xuong duoi) sau khi test,
                // day chinh la cho can dieu chinh dau tien.
                for (const OutputLine& line_block : current_page.line_blocks) {
                    if (!isValidCoordinate(line_block.start_coordinate_x) ||
                        !isValidCoordinate(line_block.start_coordinate_y) ||
                        !isValidCoordinate(line_block.end_coordinate_x) ||
                        !isValidCoordinate(line_block.end_coordinate_y)) {
                        continue;
                    }

                    float line_thickness = normalizedThickness(line_block.line_thickness);

                    painter.GraphicsState.SetStrokingColor(PdfColor(0.0, 0.0, 0.0));
                    painter.GraphicsState.SetLineWidth(line_thickness);

                    double pdf_start_y = page_height - line_block.start_coordinate_y;
                    double pdf_end_y = page_height - line_block.end_coordinate_y;

                    painter.DrawLine(line_block.start_coordinate_x, pdf_start_y,
                                      line_block.end_coordinate_x, pdf_end_y);
                }

                // ------------------------------------------------------------
                // 2. VE HINH ANH (image_blocks)
                // ------------------------------------------------------------
                for (const OutputImage& image_block : current_page.image_blocks) {
                    if (!isValidCoordinate(image_block.coordinate_x) ||
                        !isValidCoordinate(image_block.coordinate_y) ||
                        image_block.width_in_points <= 0.0f ||
                        image_block.height_in_points <= 0.0f) {
                        std::cerr << "[PdfWriter] Warning: Bo qua hinh anh co toa do/kich thuoc khong hop le: "
                                  << image_block.image_file_path << "\n";
                        continue;
                    }

                    if (!std::filesystem::exists(image_block.image_file_path)) {
                        std::cerr << "[PdfWriter] Warning: Khong tim thay file hinh anh, bo qua: "
                                  << image_block.image_file_path << "\n";
                        continue;
                    }

                    try {
                        std::unique_ptr<PdfImage> pdf_image = pdf_document.CreateImage();
                        pdf_image->Load(image_block.image_file_path);

                        double scale_x = static_cast<double>(image_block.width_in_points) / pdf_image->GetWidth();
                        double scale_y = static_cast<double>(image_block.height_in_points) / pdf_image->GetHeight();

                        // Toa do dau vao la goc TREN-TRAI cua hinh anh (theo he Y huong xuong).
                        // PdfPainter::DrawImage lai ve tu goc DUOI-TRAI cua anh (theo he Y huong len),
                        // nen phai tru them chieu cao hinh anh khi quy doi.
                        double pdf_image_x = image_block.coordinate_x;
                        double pdf_image_y = page_height - image_block.coordinate_y - image_block.height_in_points;

                        painter.DrawImage(*pdf_image, pdf_image_x, pdf_image_y, scale_x, scale_y);
                    } catch (const PdfError& image_error) {
                        std::cerr << "[PdfWriter] Warning: Loi khi ve hinh anh '"
                                  << image_block.image_file_path << "': ";
                        image_error.PrintErrorMsg();
                    }
                }

                // ------------------------------------------------------------
                // 3. VE VAN BAN (text_blocks)
                // ------------------------------------------------------------
                for (const OutputTextBlock& text_block : current_page.text_blocks) {
                    if (text_block.text_content.empty()) {
                        continue;
                    }
                    if (!isValidCoordinate(text_block.coordinate_x) ||
                        !isValidCoordinate(text_block.coordinate_y)) {
                        continue;
                    }

                    float font_size = normalizedFontSize(text_block.font_size);
                    PdfFont* text_font = getOrCreateFont(pdf_document, text_block.font_family,
                                                          text_block.is_bold, text_block.is_italic);

                    if (text_font == nullptr) {
                        std::cerr << "[PdfWriter] Warning: Khong the tao font cho chu '"
                                  << text_block.text_content << "', bo qua khoi nay.\n";
                        continue;
                    }

                    painter.TextState.SetFont(*text_font, font_size);
                    painter.GraphicsState.SetNonStrokingColor(PdfColor(0.0, 0.0, 0.0));

                    // coordinate_y dau vao duoc hieu la vi tri duong Baseline cua dong chu,
                    // tinh tu goc TREN cua trang xuong (giong quy uoc cua TextLayoutCalculator).
                    double pdf_text_y = page_height - text_block.coordinate_y;

                    painter.DrawText(text_block.text_content, text_block.coordinate_x, pdf_text_y);

                    // Gach chan thu cong neu can, vi Base14 font khong tu dong ve gach chan.
                    if (text_block.is_underline) {
                        // Do rong chu duoc uoc luong xap xi qua so ky tu, vi API do do rong
                        // chinh xac cua PdfFont phu thuoc phien ban PoDoFo cai dat.
                        // Neu can do chinh xac tuyet doi, thay doan uoc luong nay bang
                        // ham do do rong chuoi thuc te cua PdfFont/PdfTextState ban dang co.
                        double estimated_text_width =
                            static_cast<double>(text_block.text_content.size()) * font_size * 0.5;
                        double underline_offset = font_size * 0.08;
                        double underline_y = pdf_text_y - underline_offset;

                        painter.GraphicsState.SetStrokingColor(PdfColor(0.0, 0.0, 0.0));
                        painter.GraphicsState.SetLineWidth(std::max(0.5f, font_size * 0.05f));
                        painter.DrawLine(text_block.coordinate_x, underline_y,
                                          text_block.coordinate_x + estimated_text_width, underline_y);
                    }
                }

                painter.FinishDrawing();
            }

            pdf_document.Save(output_file_path);

            std::cout << "[PdfWriter] Da hoan thanh ghi file PDF tai: " << output_file_path << "\n";
            return true;

        } catch (const PoDoFo::PdfError& e) {
            std::cerr << "[PdfWriter] Loi PoDoFo nghiem trong:\n";
            e.PrintErrorMsg();
            return false;
        } catch (const std::exception& e) {
            std::cerr << "[PdfWriter] Error: " << e.what() << "\n";
            return false;
        } catch (...) {
            std::cerr << "[PdfWriter] Unknown error while writing PDF.\n";
            return false;
        }
    }

} // Kết thúc không gian tên DocumentWriters