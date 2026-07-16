#include "../../include/writers/PdfWriter.h"
#include "../../include/writers/IDocumentWriter.h"
#include <iostream>
#include <filesystem>
#include <cmath>

using namespace PoDoFo;

PdfFont* PdfWriter::getOrCreateFont(PdfMemDocument& document, const std::string& fontFamily, bool isBold, bool isItalic) {
    const std::string requested_font = fontFamily.empty() ? "Arial" : fontFamily;
    try {
        return document.CreateFont(requested_font.c_str(), isBold, isItalic, false);
    } catch (...) {
        std::cerr << "[PdfWriter] Warning: Font [" << requested_font
                  << "] unavailable, fallback to Helvetica.\n";
        try {
            return document.CreateFont("Helvetica", false, false, false);
        } catch (...) {
            return nullptr;
        }
    }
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

bool PdfWriter::write(const DocumentDataOutput& data, const std::string& output_path) {
    try {
        if (output_path.empty()) {
            std::cerr << "[PdfWriter] Error: Output path is empty.\n";
            return false;
        }

        std::filesystem::path output_pdf_path(output_path);
        if (output_pdf_path.has_parent_path()) {
            std::error_code directory_error;
            std::filesystem::create_directories(output_pdf_path.parent_path(), directory_error);
            if (directory_error) {
                std::cerr << "[PdfWriter] Error: Cannot create output directory: "
                          << output_pdf_path.parent_path() << "\n";
                return false;
            }
        }

        PdfMemDocument document;

        if (data.pages.empty()) {
            std::cerr << "[PdfWriter] Warning: No pages to render, creating an empty PDF page.\n";
        }

        const auto renderPage = [&](const OutputPage& pageData) {
            PdfPage* page = document.CreatePage(PdfPage::CreateStandardPageSize(ePdfPageSize_A4));
            
            PdfPainter painter;
            painter.SetPage(page);

            for (const auto& textBlock : pageData.texts) {
                if (textBlock.text.find_first_not_of(" \t\n\r") == std::string::npos) {
                    continue;
                }
                if (!isValidCoordinate(textBlock.x) || !isValidCoordinate(textBlock.y)) {
                    std::cerr << "[PdfWriter] Warning: Skip text block with invalid coordinates.\n";
                    continue;
                }

                PdfFont* font = getOrCreateFont(document, textBlock.font_family, textBlock.is_bold, textBlock.is_italic);
                if (font) {
                    font->SetFontSize(normalizedFontSize(textBlock.font_size));
                    painter.SetFont(font);
                } else {
                    std::cerr << "[PdfWriter] Error: No usable font available.\n";
                    return false;
                }
                
                // Do Y đã được LayoutEngine tính chuẩn PDF, ta vã trực tiếp
                painter.DrawText(textBlock.x, textBlock.y, textBlock.text.c_str());
            }

            for (const auto& line : pageData.lines) {
                if (!isValidCoordinate(line.start_x) || !isValidCoordinate(line.start_y) ||
                    !isValidCoordinate(line.end_x) || !isValidCoordinate(line.end_y)) {
                    std::cerr << "[PdfWriter] Warning: Skip line with invalid coordinates.\n";
                    continue;
                }

                painter.SetStrokeWidth(normalizedThickness(line.thickness));
                painter.DrawLine(line.start_x, line.start_y, line.end_x, line.end_y);
            }

            painter.FinishPage();
            return true;
        };

        if (data.pages.empty()) {
            OutputPage empty_page;
            if (renderPage(empty_page) == false) {
                return false;
            }
        } else {
            for (const auto& pageData : data.pages) {
                if (renderPage(pageData) == false) {
                    return false;
                }
            }
        }

        document.Write(output_path.c_str());
        std::cout << "[PdfWriter] Da hoan thanh ghi file PDF tai: " << output_path << "\n";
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