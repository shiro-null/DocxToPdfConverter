#pragma once
#include "DocumentData.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfDocument.h> // Bắt buộc phải thêm tệp tin này
#include <podofo/main/PdfFont.h>     // Bắt buộc phải thêm tệp tin này
#include <podofo/main/PdfTextState.h>
// Lớp xử lý tính toán tọa độ và bố cục cho tài liệu.
class LayoutEngine {
private:
    float current_coordinate_x;
    float current_coordinate_y;
    
    float margin_left;
    float margin_right;
    float margin_bottom;
    float margin_top;

    OutputPage current_output_page;
    DocumentDataOutput total_document_output;

    // Mới thêm: Khai báo cái tài liệu đo lường ở đây thằng cpp mới xài được
    PoDoFo::PdfMemDocument temporary_measurement_document;
    // Hàm phụ trợ: Lưu trữ trang làm việc hiện tại và thiết lập lại các thông số cho một trang mới.
    void process_new_page_creation();

public:
    // Phương thức khởi tạo đối tượng xử lý bố cục.
    LayoutEngine();

    // Phương thức tính toán tọa độ và định dạng cho toàn bộ tài liệu đầu vào.
    DocumentDataOutput calculate_document_layout(const DocumentDataInput& input_document_data);
};