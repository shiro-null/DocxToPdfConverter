Dưới đây là **Lộ trình Tối ưu hóa và Sửa lỗi Kiến trúc (Refactoring Roadmap)** cho dự án Layout Engine, được tổng hợp đầy đủ từ các rủi ro logic và hiệu năng đã xác định.

Tài liệu này được hệ thống hóa theo thứ tự ưu tiên giảm dần (từ các lỗi ảnh hưởng trực tiếp đến tính đúng đắn của dữ liệu đầu ra cho đến các điểm tối ưu hóa hiệu năng và kiến trúc).

---

## Giai đoạn 1: Khắc phục Lỗi Logic Chí mạng (Critical Fixes)

> **Mục tiêu:** Đảm bảo dữ liệu bố cục (Layout) tính toán ra hoàn toàn chính xác, không bị tràn trang, không đè chữ hoặc lấn lề.

### 1.1. Tự động tính chiều cao hàng và rớt trang cho Bảng (`TableLayoutCalculator.cpp`)

* **Mức độ ưu tiên:** Cao nhất.
* **Hiện trạng:** Đang cố định `maximum_row_height = 30.0f` và không có cơ chế lật trang khi bảng   kéo dài xuống cuối trang.
* **Giải pháp xử lý:**
1. Tính toán trước chiều cao động của từng hàng dựa trên nội dung thực tế của ô cao nhất trong hàng đó.
2. Trước khi tính toán vẽ một hàng, kiểm tra xem `current_coordinate_y - row_height` có nhỏ hơn `margin_bottom` hay không.
3. Nếu vi phạm lề dưới, kích hoạt `document_page_manager.process_new_page_creation()` để chuyển toàn bộ hàng sang trang mới.



### 1.2. Tự động ngắt dòng cho văn bản nằm trong ô Bảng

* **Mức độ ưu tiên:** Cao nhất.
* **Hiện trạng:** Văn bản trong ô bảng đang được đẩy trực tiếp ra tọa độ X mà không qua thuật toán Gom dòng (Line Builder), gây ra hiện tượng chữ bị tràn ra khỏi vách bên phải của ô.
* **Giải pháp xử lý:**
1. Tái sử dụng logic tính toán ngắt dòng của `TextLayoutCalculator` cho nội dung văn bản bên trong ô.
2. Giới hạn độ rộng khả thi của dòng trong ô bằng công thức:
`available_width = cell_width - padding_left - padding_right`.



### 1.3. Khắc phục lỗi tính toán độ dài chuỗi UTF-8 / Tiếng Việt

* **Mức độ ưu tiên:** Cao.
* **Hiện trạng:** `TextLayoutCalculator.cpp` đang duyệt ký tự theo dạng `char` và sử dụng `single_word_string.length()` để tính độ rộng dự phòng. Ký tự Tiếng Việt có dấu chiếm nhiều byte sẽ làm sai lệch kích thước chiều rộng.
* **Giải pháp xử lý:**
1. Thay thế cơ chế đếm byte bằng cơ chế đếm điểm mã Unicode (Unicode Code Points) hoặc ký tự hiển thị (Grapheme Clusters).
2. Đảm bảo hàm fallback không dùng `length()` của `std::string` để nhân với hệ số font.



---

## Giai đoạn 2: Tối ưu Hiệu năng & Xử lý Ngoại lệ (Performance & Edge Cases)

> **Mục tiêu:** Tăng tốc độ xử lý các tài liệu lớn và đảm bảo tính ổn định khi gặp dữ liệu bất thường.

### 2.1. Bộ nhớ tạm (Cache) Phông chữ khi tính kích thước văn bản

* **Mức độ ưu tiên:** Trung bình.
* **Hiện trạng:** Gọi hàm `SearchFont()` liên tục trong vòng lặp duyệt từng từ đơn, gây nghẽn hiệu năng (CPU Bottleneck) trên các tài liệu dài.
* **Giải pháp xử lý:**
1. Tạo một bộ lưu trữ tạm `std::unordered_map<std::string, PoDoFo::PdfFont*>` trong `TextLayoutCalculator`.
2. Khi gặp một phông chữ, kiểm tra trong bộ lưu trữ tạm trước; nếu chưa có mới tiến hành tìm kiếm và lưu lại con trỏ.



### 2.2. Xử lý hiện tượng tràn lề do từ đơn quá dài (Long Word Overflow)

* **Mức độ ưu tiên:** Trung bình.
* **Hiện trạng:** Nếu xuất hiện một chuỗi ký tự liền nhau không chứa khoảng trắng có độ rộng lớn hơn chiều rộng trang, dòng sẽ bị đẩy tràn sang lề phải.
* **Giải pháp xử lý:**
1. Bổ sung cơ chế bẻ từ (Word Hyphenation) hoặc bắt buộc cắt đôi chuỗi từ (Hard Break) nếu độ rộng của từ vượt quá `available_width_for_this_line`.



### 2.3. Loại bỏ việc vẽ trùng lặp các đường viền Bảng

* **Mức độ ưu tiên:** Trung bình.
* **Hiện trạng:** Mỗi ô đều tự vẽ 4 cạnh bao quanh, làm các đường ranh giới giữa hai ô kề nhau bị vẽ đè hai lần.
* **Giải pháp xử lý:**
1. Chuẩn hóa việc vẽ đường viền theo cấp Hàng/Bảng thay vì vẽ riêng lẻ ở từng Ô.
2. Chỉ vẽ đường viền phải cho ô cuối cùng của hàng, và đường viền đáy cho hàng cuối cùng của bảng.



---

## Giai đoạn 3: Refactor Cấu trúc Code (Code Cleanliness & Maintainability)

> **Mục tiêu:** Chuẩn hóa mã nguồn theo tiêu chuẩn C++ hiện đại, loại bỏ trùng lặp code và tăng tính mở rộng.

### 3.1. Chuyển đổi cơ chế Phân loại Block sang `std::visit`

* **Mức độ ưu tiên:** Thấp.
* **Hiện trạng:** `LayoutEngine.cpp` sử dụng chuỗi câu lệnh `if (auto* ... = std::get_if<...>)`.
* **Giải pháp xử lý:**
1. Áp dụng Pattern `std::visit` kết hợp với cấu trúc `OverloadVisitor` để phân loại dữ liệu đầu vào.
2. Tăng tính an toàn khi biên dịch (Compile-time safety) nếu thêm kiểu dữ liệu Block mới trong tương lai.



### 3.2. Khử trùng lặp logic kiểm tra nội dung trang trong `PageManager`

* **Mức độ ưu tiên:** Thấp.
* **Hiện trạng:** `process_new_page_creation()` và `finalize_document_processing()` chứa đoạn mã kiểm tra danh sách khối trùng nhau.
* **Giải pháp xử lý:**
1. Tách logic kiểm tra trang có chứa dữ liệu hay không thành một phương thức trợ giúp riêng lẻ (Helper Method) mang tính nội bộ.



---

## Bảng Tổng hợp Tiến độ Sửa chữa

| STT | Bổ sung / Sửa đổi | Module ảnh hưởng | Mức độ ưu tiên | Trạng thái |
| --- | --- | --- | --- | --- |
| 1 | Tính chiều cao động & Ngắt trang Bảng | `TableLayoutCalculator` | Cao | 100% |
| 2 | Xuống dòng tự động trong Ô Bảng | `TableLayoutCalculator` | Cao | 100% |
| 3 | Khắc phục đếm độ dài chuỗi UTF-8 | `TextLayoutCalculator` | Cao | 100% |
| 4 | Caching con trỏ Font `SearchFont` | `TextLayoutCalculator` | Trung bình | 100% |
| 5 | Xử lý Từ đơn dài hơn chiều rộng dòng | `TextLayoutCalculator` | Trung bình | 100% |
| 6 | Khử vẽ trùng đường viền Bảng | `TableLayoutCalculator` | Trung bình | 100% |
| 7 | Chuyển đổi sang `std::visit` | `LayoutEngine` | Thấp | 100% |
| 8 | Khử trùng lặp logic kiểm tra trang | `PageManager` | Thấp | 100% |

----
Ver_2


### Bảng Tổng Hợp Lộ Trình Ver 2 (Sạch Code & Ngoại Lệ)

STT,Vấn đề cần giải quyết,Mức độ,Module ảnh hưởng, Tiến độ
1,Khử mã nguồn trùng lặp (DRY),Trung bình,"TextLayoutCalculator, TableLayoutCalculator", 100%
2,Chống tràn lề giấy cho Hình ảnh,Trung bình,ImageLayoutCalculator, 100%
3,Tính độ rộng Bảng linh hoạt,Thấp,TableLayoutCalculator, 0%
4,"Khử các ""Con số ma thuật""",Thấp,"FontManager, TableLayoutCalculator", 0%
5,Canh đều hai bên cho từ bị băm,Thấp,TextLayoutCalculator, 0%

---

### Chi Tiết Căn Bệnh & Giải Pháp

**1. Khử mã nguồn trùng lặp (DRY - Don't Repeat Yourself)**

* **Bệnh:** Hàm băm chữ `split_text_into_individual_words` đang bị dán sao chép lặp lại y chang nhau ở cả xử lý Đoạn văn và Bảng.


* **Thuốc giải:** Gom nó lại, đẻ ra một không gian tên chung tên là `TextUtilities` để cả hệ thống xài chung. Đổi luật tách chữ một chỗ là cập nhật toàn hệ thống.

**2. Chống tràn lề giấy cho Hình ảnh (Image Overflow)**

* **Bệnh:** File hình ảnh chèn vào chưa có rào chắn kiểm tra chiều cao tối đa. Lỡ người dùng chèn cái hình bự hơn chiều cao tờ giấy, nó sẽ đâm lủng lề dưới luôn.


* **Thuốc giải:** Tính toán tổng không gian còn lại của trang. Nếu hình cao quá mức cho phép, tự động bóp tỷ lệ chiều rộng và chiều cao lại cho vừa khít mép giấy.

**3. Tính độ rộng Bảng linh hoạt (Merge Cells Ready)**

* **Bệnh:** Tính toán chiều rộng bảng đang bám víu vô duy nhất danh sách ô của hàng đầu tiên.


* **Thuốc giải:** Duyệt một vòng qua tất cả các hàng để lấy kích thước tổng lớn nhất. Dọn đường sẵn cho tương lai nếu mày muốn làm tính năng gộp ô.

**4. Khử các "Con số ma thuật" (Magic Numbers)**

* **Bệnh:** Hệ số `0.5f` khi tìm hông ra phông chữ và con số `20.0f` mặc định cho chiều cao hàng bảng đang bị "nhét cứng" vô trong logic.


* **Thuốc giải:** Đưa tụi nó lên đầu file, khai báo thành các hằng số với tên tường minh như `DEFAULT_CHARACTER_ASPECT_RATIO` hay `MINIMUM_TABLE_ROW_HEIGHT_IN_POINTS`.

**5. Canh đều hai bên (Justify) cho từ bị băm**

* **Bệnh:** Từ siêu dài bị băm hông có khoảng trắng, khiến thuật toán Justify bỏ qua dòng đó và dồn hết chữ về bên trái.


* **Thuốc giải:** Tính toán lại khoảng trống dư thừa cuối dòng rồi cộng phân bổ đều vô khoảng cách giữa các mảnh chữ bị băm để lề phải lúc nào cũng thẳng tắp.
