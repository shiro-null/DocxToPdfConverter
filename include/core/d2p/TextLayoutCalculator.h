#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h>
#include <podofo/main/PdfFont.h>
#include <podofo/main/PdfTextState.h>

namespace CoreLogic {

    // Lớp chịu trách nhiệm tính toán chiều rộng chuỗi văn bản và sắp xếp tọa độ.
    class TextLayoutCalculator {
    private:
        // Tài liệu tạm thời dùng để kích hoạt bộ quản lý phông chữ của PoDoFo
        PoDoFo::PdfMemDocument temporary_measurement_document;

    public:
        TextLayoutCalculator();

        // Phương thức xử lý tính toán tọa độ cho toàn bộ một đoạn văn bản
        void calculate_paragraph_coordinates(const InputParagraph& input_paragraph, PageManager& page_manager_reference);
    };

} // Kết thúc không gian tên CoreLogic