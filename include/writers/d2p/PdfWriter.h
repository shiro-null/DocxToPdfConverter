#pragma once
#include "IDocumentWriter.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h>
#include <string>
#include <unordered_map>

namespace DocumentWriters {

    // Lớp chịu trách nhiệm kết xuất dữ liệu cấu trúc thành tệp tin định dạng PDF.
    class PdfWriter : public IDocumentWriter {
    private:
        // Bo nho dem Font: tranh viec tao lai cung mot Font (cung ten Base14) nhieu lan
        // trong cung 1 lan goi write(). Duoc xoa (clear) moi khi bat dau ghi tai lieu moi,
        // vi con tro PdfFont* chi con hop le trong pham vi PdfMemDocument da tao ra no.
        std::unordered_map<std::string, PoDoFo::PdfFont*> font_cache_by_resolved_name;

        // Cac phương thức hỗ trợ nội bộ để khởi tạo phông chữ và chuẩn hóa dữ liệu
        PoDoFo::PdfFont* getOrCreateFont(PoDoFo::PdfMemDocument& pdf_document, 
                                         const std::string& font_family_name, 
                                         bool is_bold_format, 
                                         bool is_italic_format);

        // Quy doi ten Font tuy y (vd "Arial", "Times New Roman"...) ve 1 trong 14 Font
        // chuan (Base14) ma moi trinh doc PDF deu co san, khong can nhung font vao file.
        std::string resolveBase14FontName(const std::string& font_family_name,
                                          bool is_bold_format,
                                          bool is_italic_format) const;

        bool isValidCoordinate(float coordinate_value) const;
        float normalizedFontSize(float font_size_value) const;
        float normalizedThickness(float line_thickness_value) const;

    public:
        PdfWriter() = default;
        ~PdfWriter() override = default;

        // Triển khai phương thức xuất tài liệu từ lớp giao diện cơ sở.
        bool write(const CoreLogic::DocumentDataOutput& document_data_output, const std::string& output_file_path) override;
    };

} // Kết thúc không gian tên DocumentWriters