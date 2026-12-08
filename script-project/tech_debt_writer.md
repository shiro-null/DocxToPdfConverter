Bản tổng hợp roadmap kỹ thuật cho tầng Writer của con hàng DocxToPdfConverter được chia rõ theo ba phần tương tự như tầng Reader:

---

### PHẦN 1: CHI TIẾT CÁC LỖ HỔNG VÀ THIẾU SÓT HIỆN HỮU TRONG WRITER

#### 1. Xung đột kiến trúc và Code rác tồn đọng

* **Hai bộ Writer đá nhau chan chát:** Trong project hiện tại có file `docx_writers.cpp` tự ôm đồm toàn bộ việc khởi tạo `PdfMemDocument`, lặp trang và ép sạch font về Base14 (Helvetica, Times, Courier). Font Base14 này hoàn toàn không hỗ trợ tiếng Việt có dấu do thiếu bộ mã Unicode/CID. Trong khi đó, hệ thống thực tế đang chạy luồng `WriterFacade` (`pdf_writer.cpp` gọi `writer_facade.cpp`). Việc để tồn tại file `docx_writers.cpp` gây rối loạn luồng thực thi và tạo tech debt lớn.



#### 2. Cơ chế kiểm định tự sát (`OutputContractValidator`)

* **Chặn đứng đoạn văn bản trống:** Trong `docx_sections.cpp`, khi tài liệu có dòng Enter trống, Reader chủ động tạo một block rỗng `empty_run.text_content = ""` để giữ dãn dòng. Nhưng khi đến `OutputContractValidator::validate`, hễ thấy `block.text_content.empty()` là nó phán ngay lỗi `"Text content is empty."` và trả về `false`! Kết quả là `WriterFacade` hủy ngang toàn bộ tiến trình xuất file. Chỉ cần văn bản có một dòng trống là không bao giờ xuất được PDF.


* **Cấm tiệt trang trắng hợp lệ:** Validator bắt buộc mỗi trang phải có ít nhất một text, image hoặc line. Khi tài liệu có trang trắng có chủ đích (ví dụ ngắt trang chẵn/lẻ), validator sẽ đánh rớt toàn bộ tài liệu.


* **Hủy file cực đoan khi thiếu ảnh:** Nếu chỉ một tấm ảnh tạm trong `temp_media_docx` bị lỗi đường dẫn hoặc không tìm thấy (`!is_regular_file`), validator hủy luôn cả file PDF thay vì chỉ bỏ qua tấm ảnh đó và tiếp tục vẽ văn bản.



#### 3. Lệch tọa độ hình ảnh (Hệ quy chiếu Top-Left vs Bottom-Left)

* **Adapter tọa độ làm việc vô thưởng vô phạt:** File `core_coordinate_adapter.cpp` chỉ trả về nguyên xi tọa độ `(core_x, core_y)` mà không hề chuyển đổi gì.


* **Lỗi điểm neo của ảnh:** Trong `page_render_planner.cpp`, tọa độ ảnh từ Core được gán thẳng vào `item.lower_left`. Trong khi Word và Core định vị hình ảnh từ góc Trên-Trái (Top-Left), thì hàm `DrawImage` của PoDoFo lại vẽ từ góc Dưới-Trái (Bottom-Left). Không trừ đi chiều cao của ảnh (`y_pdf = y - height`) sẽ khiến toàn bộ hình ảnh bị tụt xuống dưới một đoạn đúng bằng chiều cao của nó hoặc trôi tuột ra mép trang.



#### 4. Bộ lọc UTF-8 tự triệt tiêu ký tự Bullet

* **Xóa sổ ký tự đầu dòng trong `content_stream_composer.cpp`:** Hàm `sanitize_utf8_text_for_font_rendering` có đoạn code kiểm tra dải mã Unicode từ `0xF000` đến `0xF0FF` và tự động biến toàn bộ thành khoảng trắng `' '`. Đây chính là vùng mã PUA (Private Use Area) mà Word dùng để lưu các ký hiệu bullet (chấm tròn, ô vuông, tích chọn) của font Symbol/Wingdings. Xóa sạch vùng này khiến toàn bộ bullet trên bản PDF biến mất không dấu vết.



#### 5. "Mù màu" và thiếu năng lực vẽ màu nền (Shading)

* **Mất sạch màu văn bản:** `PageRenderPlanner` không trích xuất mã màu `text_color` vào `RenderTextCommand`. Hàm `draw_text` trong composer không hề gọi `painter.GraphicsState.SetNonStrokingColor`. Chữ màu đỏ cảnh báo, màu xanh tiêu đề đều bị vẽ thành màu mặc định (đen).


* **Mất sạch màu đường kẻ:** `RenderLineCommand` không lưu màu của đường kẻ viền bảng. Painter vẽ đường thẳng mà không hề set `SetStrokingColor`, làm mất các đường kẻ xám hay xanh nhạt trong bảng biểu.


* **Không có lệnh vẽ nền ô bảng:** Writer hoàn toàn không có struct `RenderRectCommand` hay logic tô màu nền cho ô bảng (`shading_fill`). Các tiêu đề bảng có nền xám/xanh trên Word khi xuất sang PDF đều bị trắng trơn.



#### 6. Phân giải Font cứng nhắc và thiếu cơ chế Fallback an toàn

* **Trói chặt vào Windows:** `font_resource_resolver.cpp` dùng cứng `#ifdef _WIN32` để tìm font trong thư mục `C:\Windows\Fonts`. Khi chạy trên Linux hoặc môi trường máy ảo, hàm này trả về rỗng và ném thẳng ngoại lệ `throw std::runtime_error(...)`.


* **Bỏ quên font nội bộ:** Thư mục dự án có sẵn bộ font `assets/fonts/NotoSans-*.ttf` nhưng resolver không hề đụng tới.


* **Chết cả file vì thiếu một font:** Nếu tài liệu dùng một font lạ không có trong máy, resolver quăng exception làm `WriterFacade` bắt lỗi và hủy luôn việc tạo file PDF.



#### 7. Rủi ro khóa file (`OutputFileSink`) và nghẽn I/O Console

* **Lỗi Access Denied khi đang mở file xem:** `OutputFileSink` dùng `MoveFileExW` để ghi đè file PDF. Nếu mày vừa mở file `output.pdf` bằng Foxit Reader/Acrobat vừa bấm chạy lại engine, Windows sẽ lock file đích. Hàm ghi đè văng lỗi, file tạm `.tmp` bị xóa sạch và Facade chỉ báo một câu lỗi chung chung: `"Unable to atomically write the output PDF."`.


* **Nghẽn hiệu năng do spam log:** Trong `content_stream_composer.cpp`, mỗi một text run đều in ra console: `std::cout << "[DEBUG FONT] Text: '" ...`. Với các file biểu mẫu dài hàng ngàn từ, thao tác I/O ra console Windows sẽ bóp nghẹt tốc độ chạy, làm engine chậm đi gấp nhiều lần.



---

### PHẦN 2: PHƯƠNG ÁN CẢI THIỆN TƯƠNG ỨNG

#### 1. Chuẩn hóa kiến trúc Writer

* **Loại bỏ `docx_writers.cpp`:** Xóa bỏ hoặc đưa `docx_writers.cpp` vào kho lưu trữ, dồn toàn bộ trách nhiệm xuất PDF duy nhất về cho bộ ba `WriterFacade` -> `PageRenderPlanner` -> `ContentStreamComposer` kết hợp PoDoFo hiện đại hỗ trợ CID/Unicode font.



#### 2. Nới lỏng kiểm định hợp đồng (`OutputContractValidator`)

* **Chấp nhận text run rỗng:** Cho phép `block.text_content.empty()` đi qua hợp lệ hoặc chỉ cảnh báo cấp độ `Info/Warning`, không được trả về `false` làm dừng tiến trình.


* **Chấp nhận trang trắng:** Cho phép trang không có phần tử nào vẫn được xem là hợp lệ (để composer sinh ra một trang giấy trắng tương ứng).


* **Chuyển lỗi ảnh thành cảnh báo mềm:** Khi không tìm thấy file ảnh trên đĩa, ghi log `Warning` qua `WriterDiagnostics` và bỏ qua phần tử ảnh đó, không được đánh sập cả tài liệu.



#### 3. Chuẩn hóa hệ tọa độ hình ảnh

* **Cân chỉnh gốc tọa độ ảnh:** Trong `PageRenderPlanner::create_plan`, khi map từ `OutputImage` sang `RenderImageCommand`, tính toán lại tọa độ Y:
`pdf_y = image.coordinate_y - image.height_in_points` (hoặc tính theo chiều cao trang tùy quy ước Core). Đảm bảo ảnh nằm đúng vị trí khung chữ nhật dự tính chứ không bị thụt xuống dưới.



#### 4. Phục hồi ký tự Bullet PUA

* **Bảo tồn vùng mã `0xF000` - `0xF0FF`:** Trong `sanitize_utf8_text_for_font_rendering`, thay vì biến thành khoảng trắng `' '`, kiểm tra xem font có glyph hợp lệ hay không qua `target_font.TryGetGID`. Nếu font không hỗ trợ ký tự PUA đó, tự động chuyển nó thành ký tự bullet tròn chuẩn Unicode `•` (U+2022) để hiển thị dấu chấm đầu dòng nguyên vẹn.



#### 5. Bổ sung hệ thống Màu sắc và Vẽ nền ô

* **Truyền màu chữ:** Bổ sung trường `color` vào `RenderTextCommand`. Trong `draw_text`, phân tích chuỗi hex (ví dụ `#FF0000`) thành `PoDoFo::PdfColor` và gọi `painter.GraphicsState.SetNonStrokingColor(color)` trước khi vẽ chữ.


* **Truyền màu viền:** Bổ sung trường `color` vào `RenderLineCommand` và set `SetStrokingColor` trước khi vẽ nét `DrawLine`.


* **Thêm lệnh vẽ khối hộp (`RenderRectCommand`):** Bổ sung lệnh vẽ khối chữ nhật có tô màu vào danh sách `RenderCommand` để vẽ nền ô bảng (`cell shading`) và màu highlight của chữ. Đặt lệnh vẽ nền này lên trước các lệnh vẽ chữ và vẽ viền để không đè mất nội dung.



#### 6. Xây dựng cơ chế Font Fallback đa tầng

* **Fallback về Font Asset nội bộ:** Trong `FontResourceResolver::resolve`, nếu quét font hệ điều hành thất bại, tự động tìm vào thư mục `assets/fonts/NotoSans-Regular.ttf` có sẵn trong repo làm font dự phòng.


* **Triệt tiêu `throw runtime_error`:** Tuyệt đối không ném ngoại lệ làm sập Facade khi thiếu font. Nếu không tìm được font nào, ghi nhận chẩn đoán và fallback về font dự phòng an toàn nhất để tài liệu luôn được xuất ra trọn vẹn.



#### 7. Tối ưu I/O và Xử lý Khóa file

* **Thông báo lỗi file lock rõ ràng:** Trong `OutputFileSink`, khi `MoveFileExW` thất bại do file đang bị ứng dụng khác mở, trả về thông báo lỗi cụ thể: `"File is locked by another process (please close PDF viewer and retry)"` thay vì chỉ báo chung chung.


* **Tắt log spam debug:** Gỡ bỏ hoàn toàn dòng `std::cout << "[DEBUG FONT]..."` trong `content_stream_composer.cpp` hoặc đưa nó vào macro `#ifdef DEBUG_FONT_OUTPUT` để giải phóng nghẽn cổ chai console khi chạy test.



---

### PHẦN 3: NHỮNG THỨ CẦN SỬA NGAY ĐỂ TEST CƠ BẢN ỔN ĐỊNH

Để chạy test cơ bản không bị văng lỗi, tài liệu xuất ra được trọn vẹn, chữ canh đúng, bảng hiện rõ nét và ảnh nằm đúng vị trí, đây là danh sách các việc cần làm ngay:

| Thứ tự ưu tiên | Hạng mục cần xử lý | File liên quan | Mục đích kỹ thuật |
| --- | --- | --- | --- |
| **0 (Gấp nhất)** | **Cho phép text rỗng trong Validator** | `output_contract_validator.cpp`<br> | Xóa bỏ lệnh `return fail` khi `block.text_content.empty()`. Cứu tài liệu không bị hủy ngang ngay từ bước 1 khi gặp đoạn văn trống do bấm Enter.

 |
| **1** | **Bổ sung Font Fallback nội bộ** | `font_resource_resolver.cpp`<br> | Quét fallback về `assets/fonts/NotoSans-Regular.ttf` khi không tìm thấy font hệ thống, xóa bỏ dòng `throw std::runtime_error`. Ngăn chặn sập Facade khi gặp font lạ.

 |
| **2** | **Sửa gốc tọa độ Y cho hình ảnh** | `page_render_planner.cpp`<br> | Trừ chiều cao của hình ảnh khi chuyển sang hệ tọa độ Dưới-Trái của PDF (`y - height`). Đảm bảo ảnh không bị tụt khỏi khung hiển thị hoặc văng khỏi mép giấy.

 |
| **3** | **Bỏ triệt tiêu Bullet PUA** | `content_stream_composer.cpp`<br> | Xóa bỏ đoạn mã biến `0xF000..0xF0FF` thành khoảng trắng, thay bằng ký tự bullet Unicode `•` nếu font thiếu glyph. Đảm bảo danh sách không bị mất ký hiệu đầu dòng.

 |
| **4** | **Tắt spam log debug ra Console** | `content_stream_composer.cpp`<br> | Xóa hoặc đóng cờ debug dòng `std::cout << "[DEBUG FONT]..."`. Giải phóng nghẽn I/O console để file chạy mượt mà ngay lập tức.

 |
| **5** | **Thêm thiết lập màu tối thiểu** | `content_stream_composer.cpp`, `page_render_planner.cpp`<br> | Đưa mã màu từ `OutputTextBlock` và `OutputLine` vào lệnh render, gọi `SetNonStrokingColor` và `SetStrokingColor` trước khi vẽ. Giúp chữ và đường kẻ bảng thể hiện đúng màu sắc thay vì đen toàn bộ.

 |