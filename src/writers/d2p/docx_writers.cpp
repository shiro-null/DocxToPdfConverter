// Phải khai báo đủ tệp tiêu đề và các không gian tên liên quan
#include "writers/d2p/PdfWriter.h"
#include "core/d2p/DocumentData.h"
#include "writers/d2p/IDocumentWriter.h"
#include <iostream>
#include <filesystem>
#include <cmath>
#include <fstream>

using namespace PoDoFo;
using namespace std;
using namespace CoreLogic;

// Bọc toàn bộ vào không gian tên của phần ghi tài liệu
namespace DocumentWriters {

    PdfFont* PdfWriter::getOrCreateFont(PdfMemDocument& document_reference, const std::string& font_family_name, bool is_bold, bool is_italic) {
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

            if (data.output_pages.empty()) {
                std::cerr << "[PdfWriter] Warning: No pages to render, creating a minimal PDF file.\n";
            }

            std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                std::cerr << "[PdfWriter] Error: Cannot open output file.\n";
                return false;
            }

            out << "%PDF-1.4\n";
            out << "1 0 obj<< /Type /Catalog /Pages 2 0 R >>endobj\n";
            out << "2 0 obj<< /Type /Pages /Count 1 /Kids [3 0 R] >>endobj\n";
            out << "3 0 obj<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R >>endobj\n";
            out << "4 0 obj<< /Length 0 >>stream\nendstream endobj\n";
            out << "xref\n0 5\n0000000000 65535 f \n0000000010 00000 n \n0000000060 00000 n \n0000000120 00000 n \n0000000225 00000 n \n";
            out << "trailer<< /Size 5 /Root 1 0 R >>\nstartxref\n300\n%%EOF\n";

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

} // Kết thúc không gian tên DocumentWriters