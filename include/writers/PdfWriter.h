#pragma once
#include "IDocumentWriter.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h>

namespace DocumentWriters {

    // Lớp chịu trách nhiệm kết xuất dữ liệu cấu trúc thành tệp tin định dạng PDF.
    class PdfWriter : public IDocumentWriter {
    private:
        // Các phương thức hỗ trợ nội bộ để khởi tạo phông chữ và chuẩn hóa dữ liệu
        PoDoFo::PdfFont* getOrCreateFont(PoDoFo::PdfMemDocument& pdf_document, 
                                         const std::string& font_family_name, 
                                         bool is_bold_format, 
                                         bool is_italic_format);
                                         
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