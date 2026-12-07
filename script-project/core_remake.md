# Kiến trúc dàn trang 4 pha

## Nguyên tắc chung

Mỗi pha có một trách nhiệm rõ ràng và chỉ trao dữ liệu trung gian sang pha kế tiếp.

```text
Normalize -> Measure/Layout -> Pagination -> Finalize/Emit
```

Các pha không được lấn sân nhau:

- Pha trước không phụ thuộc vào kết quả của pha sau.
- Pha sau không đo lại dữ liệu mà Pha trước đã hoàn tất.
- Tọa độ tăng dần theo từng pha: tương đối trong hộp -> tương đối trong trang -> tuyệt đối trong trang PDF.

---

## Pha 1 - Chuẩn hóa dữ liệu và chia Section

**Mục tiêu:** Chuyển các khối tài liệu thô thành danh sách `Section` có đầy đủ cấu hình bố cục.

### Công việc chính

1. Gom `document_blocks` thành các `Section` dựa trên `InputSectionBreak`.
   - Trạng thái hiện tại `InputSectionBreak` đang bị bỏ trống trong visitor và cần được xử lý.
   - Mỗi section có thể có riêng khổ giấy, lề và bộ header/footer.

2. Chuẩn hóa các trường dữ liệu động.
   - Giữ `PAGE` và `NUMPAGES` dưới dạng token đặc biệt.
   - Ví dụ:
     - `FieldToken::CurrentPage`
     - `FieldToken::TotalPages`
   - Không thay token bằng chuỗi trang tĩnh trước khi biết tổng số trang.

### Đầu ra

Danh sách `Section`, trong đó mỗi section chứa các khối nội dung đã chuẩn hóa và các thiết lập riêng của section đó.

---

## Pha 2 - Đo đạc và dàn hộp tương đối

**Mục tiêu:** Tạo Layout IR bằng cách tính nội dung bên trong từng hộp.

### Ràng buộc bắt buộc

- Không truy cập `PageManager`.
- Không biết chiều cao trang.
- Không tự động tạo trang mới.
- Không thay đổi con trỏ phân trang tổng.

**Đầu vào:**

- Một khối dữ liệu.
- `available_width`.

**Đầu ra:**

- Các hộp đã được dàn.
- Tọa độ tương đối tính từ gốc `(0, 0)` của chính hộp đó.

### 2.1. Đoạn văn

Chuyển `InputParagraph` thành `LaidOutParagraph`.

#### Ngắt dòng

- Tách từ theo Unicode code point thay vì dựa trên số byte.
- Tính tab stop trong lúc ngắt dòng.
- Không gán cứng tab 36 pt trong quá trình tách từ rồi mới nhảy mốc ở bước vẽ.
- Trừ cả `indent_left` và `indent_right` khỏi chiều rộng khả dụng.
- Loại bỏ khoảng trắng thừa ở cuối dòng trước khi căn.
- Giữ chiều cao dòng cho các dòng trống `\n`.
- Xử lý riêng dòng kết thúc bằng ngắt cứng để không áp dụng Justify cho dòng đó.

#### Dữ liệu đầu ra của từng dòng

Mỗi `LaidOutLine` nên chứa:

| Trường | Ý nghĩa |
|---|---|
| `rel_x` | Tọa độ X tương đối |
| `baseline_y` | Vị trí baseline tương đối |
| `line_height` | Chiều cao dòng |
| `has_hard_break` | Dòng kết thúc bằng ngắt cứng hay không |

Việc lưu cờ `has_hard_break` giúp Pha phân trang hoặc căn đều không kéo giãn dòng sai.

### 2.2. Bảng

Chuyển `InputTable` thành `LaidOutTable`.

1. Chốt độ rộng từng cột.
2. Với mỗi ô:
   - Chạy đúng một lượt thuật toán dàn đoạn văn và ảnh.
   - Sử dụng chiều rộng khả dụng của ô.
   - Lưu `vector<LaidOutBlock>` trực tiếp trong ô.
3. Sau khi các hộp con đã được dàn:
   - Tính chiều cao tự nhiên của từng ô.
   - Tính chiều cao hàng.
   - Áp dụng luật chiều cao `Exact`, `AtLeast` hoặc `Auto`.

Mỗi ô chỉ được dàn một lần trong pha này.

### 2.3. Ảnh

Chuyển `InputImage` thành `LaidOutImage`.

- Kiểm tra file và kích thước ngay trong Pha 2.
- Nếu kích thước không hợp lệ hoặc nhỏ hơn hoặc bằng `0`:
  - Gắn trạng thái lỗi.
  - Đặt kích thước hiển thị là `0`.
  - Không cho kích thước âm làm lệch con trỏ Y.
- Tách rõ ảnh inline và ảnh floating:
  - Ảnh inline tham gia dòng.
  - Ảnh floating không được đẩy con trỏ Y bằng cách của ảnh inline.

---

## Pha 3 - Phân trang và cắt mảnh

**Mục tiêu:** Đưa Layout IR vào từng `PageDraft` theo chiều cao và lề thực tế.

Từ pha này mới bắt đầu quan tâm tới:

- Chiều cao trang.
- Lề trên và lề dưới.
- Con trỏ Y.
- Khoảng trống còn lại (`remaining_y`).

Pha này không đo lại chữ hoặc hình; chỉ sắp xếp và cắt các hộp đã layout ở Pha 2.

### 3.1. Xếp đoạn văn

Với mỗi `LaidOutParagraph`:

1. Kiểm tra toàn bộ đoạn có vừa `remaining_y` hay không.
2. Nếu vừa:
   - Đưa nguyên đoạn vào trang hiện tại.
3. Nếu không vừa:
   - Chia `LaidOutLine` thành hai mảnh.
   - Các dòng vừa trang thuộc mảnh của trang cũ.
   - Các dòng còn lại thuộc mảnh của trang mới.

Khi shading chạy theo từng mảnh, vùng nền của đoạn văn sẽ ôm đúng từng phần trên từng trang thay vì dùng chiều cao âm hoặc chiều cao toàn đoạn.

Lưu ý: vì Pha 2 đã biết tổng số dòng, Pha 3 có thể bổ sung sau:

- `keepLines`
- `keepWithNext`
- chống dòng mồ côi
- kiểm soát widow/orphan

### 3.2. Xếp bảng

Duyệt từng `LaidOutRow`.

#### Khi hàng không vừa trang hiện tại

- Nếu `cant_split == true` hoặc khoảng trống quá hẹp:
  - Đưa nguyên hàng sang trang mới.
- Nếu `cant_split == false`:
  - Cắt đồng bộ tất cả ô theo cùng một mức Y.
  - Phần dòng vừa khung thuộc `TopRowFragment`, gắn vào trang cũ.
  - Phần dòng còn lại thuộc `BottomRowFragment`, chuyển sang trang mới.
  - Nếu phần dư vẫn cao hơn một trang, lặp lại cho đến khi toàn bộ hàng được phân ra đầy đủ.

Mỗi ô trong cùng hàng phải được cắt ở cùng mức tương ứng để không làm méo cấu trúc bảng.

#### Hàng tiêu đề lặp lại

Nếu hàng có `tblHeader`:

- Khi bảng sang trang mới, nhân bản hàng tiêu đề.
- Gắn hàng tiêu đề lên đầu bảng ở trang mới.

### 3.3. Quy tắc tạo trang

Một `PageDraft` chỉ được tạo khi:

- Có nội dung thân bài thực sự; hoặc
- Tài liệu có ngắt trang chủ động.

Không tạo trang chỉ vì Header/Footer. Quy tắc này tránh dư trang trắng ở cuối tài liệu.

---

## Pha 4 - Finalize, điền Field và xuất tọa độ

**Mục tiêu:** Hoàn thiện từng trang bằng header/footer, trường động và tọa độ PDF tuyệt đối.

Tại thời điểm này:

- Danh sách `PageDraft` đã chốt.
- Tổng số trang `total_pages` đã được xác định chính xác.

### 4.1. Header và Footer

Với từng trang của từng section:

1. Chọn đúng mẫu header/footer:
   - Trang đầu.
   - Trang chẵn.
   - Trang lẻ.
   - Mẫu mặc định.
2. Thay token động bằng giá trị thực:
   - `PAGE`
   - `NUMPAGES`
3. Chạy lại Pha 2 cho nội dung header/footer để tính độ rộng chính xác.
4. Căn lề và dàn từng đoạn trong header/footer.
5. Giảm con trỏ Y sau mỗi đoạn để các đoạn không đè lên nhau.

Các trường động trong body cũng được thay thế theo cùng quy tắc.

### 4.2. Chuyển sang tọa độ tuyệt đối

Với mỗi mảnh đã layout:

```text
pdf_x = page_origin_x + fragment.rel_x
pdf_y = page_origin_y + fragment.rel_y
```

Sau đó cộng tọa độ mảnh với gốc trang để tạo tọa độ tuyệt đối trong PDF.

### 4.3. Xuất `OutputPage`

Đưa dữ liệu vào danh sách đầu ra theo thứ tự lớp vẽ `Z-order`:

1. Nền
   - `rectangle_blocks`
2. Đường viền
   - `line_blocks`
3. Ảnh
   - `image_blocks`
4. Chữ
   - `text_blocks`

Thứ tự này giữ cho nền không che chữ, đường viền không che ảnh hoặc nội dung, và nội dung luôn nằm trên cùng.

---

## Kết quả mong muốn

Sau 4 pha, hệ thống phải tạo ra:

- Layout IR rõ ràng và dễ kiểm tra.
- Tọa độ tương đối chính xác.
- Phân trang ổn định.
- Cắt bảng không làm lệch ô.
- Header/Footer không làm sai tổng số trang.
- Tọa độ PDF cuối cùng đúng thứ tự và lớp vẽ.
