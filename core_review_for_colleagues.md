# Ghi chú review core cho đồng nghiệp

## Tình trạng hiện tại

- Dự án hiện tại build thành công.
- Khi chạy demo, chương trình đi đến bước layout engine nhưng dừng lại ở runtime với mã lỗi 1 trước khi hoàn tất luồng output.
- Dựa trên kết quả kiểm tra hiện tại, vấn đề còn lại có khả năng nằm ở đường dẫn core layout/runtime, chứ không phải ở phần writer build.

## Những gì đã kiểm tra

- Build thành công với cấu hình CMake hiện tại.
- Chạy executable demo và quan sát thấy chương trình in thông báo bắt đầu layout engine rồi thoát bất thường.
- Đã xem lại các module core liên quan đến pipeline layout:
  - layout engine
  - page manager
  - text layout calculator
  - image layout calculator
  - table layout calculator
  - font manager

## Các điểm chính cần xem lại ở core

### 1. Tính nhất quán của hệ tọa độ
Core hiện đang dùng nhiều giả định layout khác nhau giữa các module. Điều này có thể gây ra vị trí đặt sai, lệch trang hoặc bất ổn khi output layout được dùng ở bước tiếp theo.

Điểm cần tập trung:
- Chuẩn hóa hệ tọa độ cho tất cả các thành phần layout.
- Làm cho cách xử lý trục Y rõ ràng và thống nhất giữa text, image và table.

### 2. Độ an toàn của state layout
Logic quản lý page và cursor hiện đang khá nhạy cảm với các trạng thái chuyển đổi trong quá trình layout. Nếu một block vượt quá không gian còn lại của trang hoặc state layout bị lệch, quá trình có thể dừng trước khi tạo output cuối cùng.

Điểm cần tập trung:
- Thêm guard check cho page size không hợp lệ, khoảng cách bằng 0 hoặc âm, và vị trí cursor không hợp lệ.
- Đảm bảo page break và cập nhật cursor đủ robust.

### 3. Độ tin cậy của font measurement
Chiều rộng chữ được đo qua logic lookup font và fallback. Nếu font resolution không ổn định hoặc fallback bị dùng ngoài ý muốn, việc wrap dòng và định vị sẽ bị sai.

Điểm cần tập trung:
- Xem lại behavior của font fallback.
- Làm logic đo kích thước chữ rõ ràng và dễ kiểm tra hơn.

### 4. Xử lý page break và overflow
Logic hiện tại cho image và table đã có xử lý page break nhưng vẫn khá mỏng khi nội dung tiến gần mép trang hoặc vượt quá vùng còn lại.

Điểm cần tập trung:
- Cải thiện overflow check trước khi đặt nội dung.
- Đảm bảo chiều cao nội dung được tính toán cẩn thận trước khi quyết định layout.

### 5. Logging và diagnostics
Core hiện chưa có diagnostics runtime đủ chi tiết để biết block nào hoặc bước tính toán nào đang gây lỗi.

Điểm cần tập trung:
- Thêm log cho block type, page index, vị trí cursor, chiều rộng/chiều cao còn lại, và lý do page break hoặc layout bị bỏ qua.

## Các file nên xem trước

- [covert_pdf/src/core/d2p/layout_engine.cpp](covert_pdf/src/core/d2p/layout_engine.cpp)
- [covert_pdf/src/core/d2p/page_manager.cpp](covert_pdf/src/core/d2p/page_manager.cpp)
- [covert_pdf/src/core/d2p/text_layout_calculator.cpp](covert_pdf/src/core/d2p/text_layout_calculator.cpp)
- [covert_pdf/src/core/d2p/image_layout_calculator.cpp](covert_pdf/src/core/d2p/image_layout_calculator.cpp)
- [covert_pdf/src/core/d2p/table_layout_calculator.cpp](covert_pdf/src/core/d2p/table_layout_calculator.cpp)
- [covert_pdf/src/core/d2p/font_manager.cpp](covert_pdf/src/core/d2p/font_manager.cpp)
- [covert_pdf/include/core/d2p/DocumentData.h](covert_pdf/include/core/d2p/DocumentData.h)
- [covert_pdf/main.cpp](covert_pdf/main.cpp)

## Thông điệp gợi ý để gửi cho đồng nghiệp

Project hiện tại build thành công, nhưng demo runtime dừng lại với mã lỗi 1 sau khi vào bước layout engine. Vấn đề có vẻ nằm ở đường dẫn core layout/runtime thay vì ở phần writer build. Các điểm đáng ưu tiên để xem lại là xử lý hệ tọa độ, độ an toàn của state layout, độ tin cậy của font measurement, xử lý overflow/page break và việc bổ sung diagnostics ở core. Đây là nơi phù hợp để bắt đầu điều tra sâu hơn.
