#include "../../include/writers/PdfWriter.h"
#include "../../include/writers/IDocumentWriter.h"
#include <iostream>

using namespace PoDoFo;

PdfFont* PdfWriter::getOrCreateFont(PdfMemDocument& document, const std::string& fontFamily, bool isBold, bool isItalic) {
    try {
        return document.CreateFont(fontFamily.c_str(), isBold, isItalic, false);
    } catch (...) {
        return document.CreateFont("Helvetica", false, false, false);
    }
}

bool PdfWriter::write(const DocumentDataOutput& data, const std::string& output_path) {
    try {
        PdfMemDocument document;

        for (const auto& pageData : data.pages) {
            PdfPage* page = document.CreatePage(PdfPage::CreateStandardPageSize(ePdfPageSize_A4));
            
            PdfPainter painter;
            painter.SetPage(page);

            for (const auto& textBlock : pageData.texts) {
                PdfFont* font = getOrCreateFont(document, textBlock.font_family, textBlock.is_bold, textBlock.is_italic);
                if (font) {
                    font->SetFontSize(textBlock.font_size);
                    painter.SetFont(font);
                }
                
                // Do Y đã được LayoutEngine tính chuẩn PDF, ta vã trực tiếp
                painter.DrawText(textBlock.x, textBlock.y, textBlock.text.c_str());
            }

            for (const auto& line : pageData.lines) {
                painter.SetStrokeWidth(line.thickness);
                painter.DrawLine(line.start_x, line.start_y, line.end_x, line.end_y);
            }

            painter.FinishPage();
        }

        document.Write(output_path.c_str());
        std::cout << "[PdfWriter] Da hoan thanh ghi file PDF tai: " << output_path << "\n";
        return true;

    } catch (const PoDoFo::PdfError& e) {
        std::cerr << "[PdfWriter] Loi PoDoFo nghiem trong:\n";
        e.PrintErrorMsg();
        return false;
    }
}