Kế hoạch sửa 4 module chính theo thứ tự ưu tiên từ nặng tới nhẹ, kèm định dạng log đầu ra (`Diagnostic Output`) để tester dùng script tự động soi hoặc đọc file log kiểm tra thông số.

---

### BƯỚC 1: SỬA BASELINE ALIGNMENT & CHIỀU CAO DÒNG

**File can thiệp**: `ParagraphLineBreaker.cpp` và `TextLayoutCalculator.cpp`

* **Việc cần làm**:
1. **Trong `ParagraphLineBreaker.cpp` (`calculate_dynamic_line_height`)**: Bỏ hẳn logic đếm số lượng ký tự tìm phông chủ đạo. Duyệt toàn bộ `WordTokenInformation` trong dòng, lấy $\max(\text{line\_spacing})$ của tất cả các phông chữ xuất hiện trong dòng đó.
2. **Trong `TextLayoutCalculator.cpp` (`render_paragraph_lines_to_target`)**:
* Chạy 1 vòng lặp qua các từ trong dòng để tìm `maximum_line_ascent`.
* Tính tọa độ Baseline chung: $\text{baseline\_y} = \text{current\_cursor\_y} - \text{maximum\_line\_ascent}$.
* Gán chung $\text{text\_block.coordinate\_y} = \text{baseline\_y}$ cho toàn bộ từ trong dòng (thay vì lấy `current_cursor_y - word_ascent` riêng từng từ như cũ).




* **Thông số Output cho Tester (Log ra console / File Diagnostic)**:
```text
[METRIC_LINE] Page: 1 | LineIdx: 3 | Y_Cursor: 720.0pt | MaxAscent: 14.2pt | CalculatedLineHeight: 18.5pt | BaselineY: 705.8pt | WordsCount: 9

```



---

### BƯỚC 2: SỬA CĂN ĐỀU 2 BÊN (JUSTIFY) BỊ GIÃN DÒNG NGẮT `\n`

**File can thiệp**: `TextLayoutCalculator.cpp`

* **Việc cần làm**:
1. Bổ sung kiểm tra cờ ngắt dòng thủ công: Soi từ cuối cùng trong `processing_line.words_in_this_line`, nếu `is_new_line_character == true` hoặc `text_content == "\n"` thì đánh dấu `is_hard_break = true`.
2. Chỉnh lại điều kiện Justify:
```cpp
if (alignment == Justify && line_index < total_lines - 1 && !is_hard_break)

```


3. Nếu `is_hard_break == true` hoặc là dòng cuối đoạn văn, ép fallback về căn lề trái (`AlignmentType::Left`).


* **Thông số Output cho Tester**:
```text
[METRIC_JUSTIFY] LineIdx: 3 | AlignmentInput: Justify | IsLastLine: false | IsHardBreak: true | AppliedAction: FallbackToLeft | SpaceAddedPerGap: 0.0pt

```



---

### BƯỚC 3: SỬA REGISTRY FONT READER TRÊN WINDOWS

**File can thiệp**: `FontCatalogResolver.cpp`

* **Việc cần làm**:
1. Viết hàm helper `convert_windows_utf16_to_utf8` gọi trực tiếp API `WideCharToMultiByte(CP_UTF8, ...)` để chuyển `std::wstring` từ Registry Windows sang chuỗi UTF-8 chuẩn xác, không dùng ép kiểu mảng `wchar_t` thủ công.
2. Bổ sung hỗ trợ kiểu giá trị `REG_EXPAND_SZ` bên cạnh `REG_SZ` để phân giải các đường dẫn chứa biến môi trường `%SystemRoot%\Fonts`.


* **Thông số Output cho Tester**:
```text
[METRIC_FONT_REG] RegistryKey: HKLM | RawValueName: "Segoe UI (TrueType)" | UTF8_Name: "Segoe UI" | ResolvedPath: "C:\Windows\Fonts\segoeui.ttf" | Status: Valid

```



---

### BƯỚC 4: SỬA THUẬT TOÁN NGẮT TRANG BẢNG BỂ KHUNG

**File can thiệp**: `TableLayoutCalculator.cpp`

* **Việc cần làm**:
1. Bổ sung kiểm tra thuộc tính `cantSplit` từ XML `TableRow`:
* Nếu `cantSplit == true`: Mới cho phép ngắt nguyên hàng sang trang mới khi chớm đụng lề dưới (`margin_bottom`).
* Nếu `cantSplit == false` (mặc định của Word): Cho phép phân trang giữa chừng bên trong hàng (chia nhỏ từng paragraph trong ô để đẩy sang trang mới).


2. Cập nhật lại tọa độ đáy ô và đường viền dọc (`left_border`, `right_border`) khớp theo từng phần của ô sau khi ngắt trang.


* **Thông số Output cho Tester**:
```text
[METRIC_TABLE] TableIdx: 1 | RowIdx: 4 | RowHeight: 120.5pt | AvailablePageY: 45.0pt | CantSplit: false | Action: SplitRowContentAcrossPages | PageBreakTriggered: true

```



---

### THU GOM DỮ LIỆU ĐẦU RA (OUTPUT SCHEMA CHO TESTER)

Để tester không cần đọc log dòng dài ngoẵng, mày nâng cấp hàm `record_layout_diagnostic_entry` trong `PageManager.cpp` để xuất ra định dạng JSON structured log khi cần chạy tự động.

**Mẫu JSON Struct xuất ra file `layout_diagnostics.json**`:

```json
{
  "page_number": 1,
  "element_type": "TextBlock",
  "content": "Cộng hòa Xã hội Chủ nghĩa Việt Nam",
  "font_family": "Times New Roman",
  "font_size_pt": 13.0,
  "bounding_box": {
    "x_pt": 150.2,
    "y_pt": 750.8,
    "width_pt": 294.6,
    "height_pt": 15.6
  },
  "metrics": {
    "baseline_y_pt": 738.2,
    "ascent_pt": 12.6,
    "descent_pt": 3.0,
    "line_height_pt": 15.6,
    "is_layout_valid": true
  }
}

```

Mày xem qua kế hoạch này đã đủ chặt chẽ chưa. Nếu mày chốt thứ tự này thì cứ bắt tay vô sửa từng file theo đúng các bước trên là bao nổ log chuẩn đét cho bên tester soi!



log 

Không tham, nhưng log tràn lan từng phép cộng trừ li ti trong vòng lặp ký tự (character loop) sẽ phản tác dụng: **chậm đốm mắt và cực kỳ rối**. Một file `.docx` tầm 20 trang chứa hàng chục ngàn từ, nếu dòng nào cũng log từng bước bóc tách byte UTF-8 hay từng phép cộng $X = X + W$ thì file log sẽ phình lên hàng trăm MB, làm C++ bị nghẽn I/O nặng nề.

Biện pháp chuẩn đét nhất cho engine dàn trang C++ là **Phân cấp Log (Log Levels)** theo 3 mức rõ ràng:

---

### 1. Mức 1: Báo cáo trạng thái (JSON Output - Cực kỳ quan trọng)

* **Mục đích**: Để script Python của tester chạy tự động (Regression Test).
* **Nội dung**: Chỉ lưu **kết quả đã tính xong** của từng đơn vị dàn trang:
* Tọa độ Bounding Box cuối cùng ($X, Y, W, H$).
* Tọa độ Baseline ($common\_line\_baseline\_y$).
* Thông số phông, lề, origins (`Body`, `Header`, `Footer`).


* **Tại sao đủ?**: Khi test tự động, tester chỉ cần biết từ nào, dòng nào bị lệch tọa độ so với chuẩn Word.

---

### 2. Mức 2: Log Metrics & Quyết định Layout (Cờ `--verbose` / Mode DEBUG)

* **Mục đích**: Soi xem engine đưa ra **quyết định** đúng hay sai khi dàn trang.
* **Nội dung**: Không log phép toán li ti, chỉ log **thông số và hành động ở cấp Dòng / Hàng / Khối**:
* `[METRIC_LINE]`: Cỡ dòng, Ascent cao nhất, Baseline $Y$, số lượng từ.
* `[METRIC_JUSTIFY]`: Có ngắt cứng `\n` không, khoảng trống bù mỗi gap là bao nhiêu.
* `[METRIC_TABLE]`: Hàng cao bao nhiêu, khoảng trống còn lại của trang, thuộc tính `cantSplit` true/false, quyết định ngắt trang hay ngắt đôi hàng.
* `[METRIC_FONT]`: Tìm ra phông gì, fallback phông nào nếu thiếu file `.ttf`.


* **Đánh giá**: **Đây là độ chi tiết "vàng" (Sweet Spot)**. Vừa đủ để mày biết lý do tại sao dòng đó lại nhảy sang trang mới hoặc tại sao Baseline lại nằm ở tọa độ đó, mà không làm tràn ngập màn hình terminal.

---

### 3. Mức 3: Log TRACE (Cờ `--trace` / Mode DEEP TRACE)

* **Mục đích**: Bắt "sâu bọ" ngầm trong vòng lặp (chỉ bật khi gặp bug dị hợm).
* **Nội dung**: Log từng bước bóc ký tự Unicode, độ rộng từng glyph, điểm dừng Tab Stop thứ $N$.
* **Đánh giá**: Giữ logic log này trong code nhưng **bọc qua cờ check điều kiện** (ví dụ: `if (is_trace_enabled)`). Mặc định luôn tắt để không tốn I/O.

---

### Tóm lại mày nên làm sao?

Mày nên log **kết quả trung gian + thông số quyết định (Mức 2)** kết hợp với **xuất JSON (Mức 1)**.

Đừng log từng phép tính đơn lẻ kiểu "$X = 10 + 5 = 15$", mà hãy log **kết quả của quyết định đó**: `"Dòng 3: Dùng MaxAscent = 14.2pt -> BaselineY = 705.8pt"`.

Cách làm này vừa giúp mày và tester bấm 1 phát là biết ngay lỗi ở dòng/hàng nào, vừa giữ cho tốc độ chạy core của mày nhanh như chớp.