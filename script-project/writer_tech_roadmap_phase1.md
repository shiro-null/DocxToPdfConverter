# ĐÁNH GIÁ KIẾN TRÚC & LỘ TRÌNH NÂNG CẤP - MODULE PDF WRITER (PHASE 2)

**Người phụ trách:** Phong
**Trạng thái hiện tại:** Phiên bản MVP (Cơ bản) đã hoàn thiện với kiến trúc xuất sắc.
**Mục tiêu lộ trình:** Nâng cấp cấu trúc `RenderPlan` và cập nhật logic vẽ để tương thích với các dữ liệu mở rộng từ CoreLogic (đổ màu nền, xoay hình, v.v.).

---

## 🟢 ĐÁNH GIÁ KIẾN TRÚC HIỆN TẠI (NHỮNG ĐIỂM SÁNG)

*Ghi nhận hệ thống Writer hiện tại đã được thiết kế cực kì chuẩn chỉ, tuân thủ nguyên tắc Clean Architecture:*

1. **Phòng thủ dữ liệu cực tốt:** Lớp `OutputContractValidator` rà soát lỗi dữ liệu từ Core rất cẩn thận, ngăn chặn tuyệt đối lỗi văng ứng dụng khi gặp tọa độ Not-A-Number (NaN) hay sai chuẩn UTF-8.


2. **Quản lý Phông chữ thông minh:** Lớp `FontResourceResolver` thiết lập bộ đệm (cache) cực xịn, chủ động dùng phông Noto Sans an toàn, tránh lỗi rớt chữ khi xuất PDF trên các máy khác nhau.


3. **Bảo vệ toàn vẹn tệp tin:** Hàm `write_atomically` lưu file tạm `.tmp` trước khi đổi tên, tránh lỗi hỏng tệp khi mất điện hay sập nguồn.


4. **Bảo vệ Single Source of Truth của Core:** Lớp `CoreCoordinateAdapter` tôn trọng triệt để hệ trục tọa độ mà Core gửi sang, thiết lập ranh giới tách bạch nhưng không tự ý "lật trục" sai logic.


5. **Mẫu thiết kế rành mạch:** Sự xuất hiện của `WriterFacade` và `PageRenderPlanner` giúp ẩn đi các luồng gọi thư viện PoDoFo phức tạp, giữ cho giao diện xuất dữ liệu rất gọn gàng.



=> *Kết luận Phase 1: Giao thức xuất file (Output) cho dữ liệu văn bản thuần (Text, Line, Image) chạy tốt.*

---

## 🟡 LỘ TRÌNH NÂNG CẤP (PHASE 2: TƯƠNG THÍCH MỞ RỘNG)

*Module Reader vừa trích xuất thêm các thuộc tính phức tạp. Module Core chuẩn bị mở rộng kiểu dữ liệu. Yêu cầu Writer cập nhật hệ thống `RenderPlan` và API của PoDoFo để hứng dữ liệu mới.*

### Lỗ hổng 1: Thiếu khả năng đổ màu nền (Background Shading)

* **Vấn đề:** PDF không có khái niệm "nền văn bản", nó chỉ vẽ hình chữ nhật có màu ở dưới chữ. Hệ thống Command hiện tại chưa có loại lệnh này.


* **Hành động cần làm:**
1. Tạo thêm `struct RenderRectangleCommand` trong `RenderPlan.h` (chứa: `RenderPoint lower_left`, `width`, `height`, `std::string fill_color`).
2. Đưa `RenderRectangleCommand` vào biến thể gộp `using RenderCommand = std::variant<...>`.


3. Trong `ContentStreamComposer`, thêm luồng `if constexpr` cho lệnh này, gọi hàm tô màu khối chữ nhật của PoDoFo (ví dụ: `painter.DrawRect` kết hợp `SetFillColor`).





### Lỗ hổng 2: Thiếu thuộc tính mở rộng cho Văn bản (`RenderTextCommand`)

* **Vấn đề:** `RenderTextCommand` hiện tại chỉ có in đậm, in nghiêng, gạch chân. Core chuẩn bị nhả thêm màu chữ, gạch ngang và khoảng cách kí tự.


* **Hành động cần làm:**
1. Thêm biến vào `RenderTextCommand` (trong `RenderPlan.h`):


* `bool is_strikethrough = false;`
* `std::string text_color;` (mã HEX)
* `float character_spacing_in_points = 0.0f;`


2. Trong `ContentStreamComposer::draw_text`:


* Nếu `text_color` có giá trị, gọi lệnh `SetFillColor` của PoDoFo để đổi màu mực.
* Nếu `is_strikethrough == true`, bổ sung logic vẽ đường kẻ đè ngang tâm chữ (tương tự như thuật toán đang làm cho lệnh gạch chân).





### Lỗ hổng 3: Thiếu thông số xoay Hình ảnh (`RenderImageCommand`)

* **Vấn đề:** Lệnh vẽ hình hiện tại mặc định hình luôn thẳng đứng. Reader đã đọc được góc xoay của ảnh nổi.


* **Hành động cần làm:**
1. Thêm biến `float rotation_degrees = 0.0f;` vào `RenderImageCommand`.


2. Trong `ContentStreamComposer`, trước khi gọi `painter.DrawImage`, cần kiểm tra nếu `rotation_degrees != 0.0f` thì sử dụng lệnh lưu trạng thái ma trận hình học (`Save()`), xoay trục tọa độ (rotate), vẽ ảnh, rồi phục hồi lại (`Restore()`) để ảnh nghiêng đúng góc.





### Lỗ hổng 4: Kiểm duyệt an toàn (Contract Validator) phải mở rộng

* **Vấn đề:** Nếu thêm màu nền (`RenderRectangleCommand`) thì bộ rà soát lỗi cũng phải học cách kiểm tra mã màu đó.
* **Hành động cần làm:** Mở rộng tệp `output_contract_validator.cpp`. Thêm vòng lặp kiểm tra mảng khối màu chữ nhật: tọa độ/kích thước phải dương (`finite_positive`), chuỗi mã màu phải không rỗng và chứa ký tự hợp lệ.



