Bản tổng hợp roadmap kỹ thuật cho tầng Reader và Core của con hàng DocxToPdfConverter được chia rõ theo ba phần mày yêu cầu:

---

### PHẦN 1: CHI TIẾT CÁC LỖ HỔNG VÀ THIẾU SÓT HIỆN HỮU TRONG CODE

#### 1. Hệ thống Trang & Phân đoạn (Section & Page Setup)

* **Gãy liên kết Section Break nội đoạn:** Trong `DocxReader::Parse` (`docx_reader.cpp`), reader chỉ bốc đúng một node `<w:sectPr>` nằm cuối cùng trong `<w:body>`. Toàn bộ các thẻ `<w:sectPr>` nằm kẹp giữa các đoạn văn bản (`w:p/w:pPr/w:sectPr`) bị bỏ qua. Nếu tài liệu đổi khổ giấy từ dọc (Portrait) sang ngang (Landscape) ở giữa chừng, toàn bộ các trang phía trước đều bị ép theo khổ giấy của trang cuối cùng.


* **Thất lạc file quan hệ (Relationships) của Header/Footer:** Trong `docx_reader.cpp`, hàm `parseHeaderFooterPart` dùng chung bản đồ quan hệ `image_relationships_map` bóc từ `word/_rels/document.xml.rels`. Header và footer thực tế quản lý tài nguyên ảnh độc lập tại `word/_rels/header1.xml.rels` và `footer1.xml.rels`. Khi header/footer chứa logo, việc tra cứu ID quan hệ vào bảng rels của thân bài sẽ làm mất ảnh hoặc nạp nhầm ảnh.


* **Bỏ sót cấu hình tài liệu toàn cục (`settings.xml`):** `docx_reader.cpp` chưa nạp file `word/settings.xml`. Do đó, cờ `<w:evenAndOddHeaders/>` (phân biệt header/footer trang chẵn - lẻ) và giá trị bước nhảy tab mặc định `<w:defaultTabStop>` (thường là 720 twips = 36 pt) hoàn toàn bị thiếu trong dữ liệu đầu vào.



#### 2. Dựng lưới và Khung viền Bảng (Table & Grid)

* **Mất sạch đường kẻ phân chia ô (`insideH`, `insideV`):** Hàm `parseBorderGroup` trong `docx_tables.cpp` chỉ đọc đúng 4 cạnh bao ngoài gồm `top`, `bottom`, `left`, `right`. Đa số bảng biểu chuẩn Word không khai báo viền cho từng ô riêng lẻ mà định nghĩa đường kẻ ngang (`w:insideH`) và kẻ dọc (`w:insideV`) ở cấp độ thuộc tính bảng (`w:tblPr/w:tblBorders`). Bỏ qua hai thuộc tính này làm bảng xuất ra PDF bị rỗng ruột viền bên trong.


* **Lệch tọa độ cột do bỏ qua ô thụt lề (`gridBefore`, `wBefore`):** Vòng lặp duyệt ô trong `docx_tables.cpp` mặc định cột đầu tiên của mọi hàng đều có chỉ số `grid_column_index = 0`. Khi một hàng có thẻ `<w:gridBefore>` (bỏ trống N cột đầu), các ô thực tế bị dồn hết về bên trái, làm sai toàn bộ cơ chế tính toán gộp ô dọc (`vMerge`) qua các dòng.


* **Thiếu kiểm soát ngắt trang ở cấp độ dòng (`cantSplit`):** `parseRowProperties` trong `docx_tables.cpp` không bóc thẻ `<w:cantSplit>`. Core không biết dòng nào được phép tách đôi qua trang mới và dòng nào phải giữ nguyên khối, dẫn tới chữ trong bảng bị cắt ngang mép trang hoặc tràn ra ngoài khung in.



#### 3. Định dạng Đoạn, Ký tự và Kế thừa Style

* **Gãy chuỗi kế thừa Style mặc định (`docDefaults`):** Trong `docx_sections.cpp`, nhánh `if (paragraph_style_id.empty() == false)` khiến các đoạn văn bản trơn (không khai báo `w:pStyle`) bị bỏ qua hoàn toàn việc gọi `applyParagraphStyleBase`. Điều này làm đoạn văn không nhận được định dạng từ `docDefaults` (font mặc định, cỡ chữ gốc, dãn dòng gốc) đã lưu trong `StylesDefinition`.


* **Bỏ rơi thuộc tính thụt lề phải (`w:ind w:right` / `w:end`):** Hàm `parseParagraphPropertiesInto` trong `docx_styles.cpp` chỉ xử lý `left`, `firstLine`, `hanging`. Khi văn bản có thụt lề phải, Core không nhận được thông số giới hạn lề phải nên tiếp tục ngắt dòng sát biên lề trang.


* **Sai ngữ nghĩa ngắt trang cứng (`w:br w:type="page"`):** Trong `docx_paragraphs.cpp`, gặp thẻ ngắt trang giữa các run thì cờ `contains_page_break` lập tức gán cho toàn bộ đoạn văn qua `page_break_after = true`. Cách làm này biến ngắt trang nội dòng thành ngắt trang cuối đoạn, đẩy sai vị trí chữ sang trang mới.


* **Lỗi gióng hàng danh sách số và Bullet:** Hàm `generateListLabel` trong `docx_numbering.cpp` tự động cộng chuỗi `+ " "` thô thiển. Chuẩn Word sử dụng cơ chế dãn tab (`<w:suff w:val="tab"/>`) kết hợp với thụt dòng treo (`hanging indent`). Ép dấu cách thường vào chuỗi text làm chữ của các mục danh sách không thể gióng thẳng hàng dọc. Thêm vào đó, font riêng của ký tự bullet (`w:lvl/w:rPr/w:rFonts`) bị vứt bỏ, khiến Core dùng font chữ thường vẽ bullet dẫn tới lỗi vỡ font.



#### 4. Hình ảnh và Ký tự Đặc biệt

* **Mất hệ quy chiếu tọa độ ảnh nổi (`floating image`):** `docx_paragraphs.cpp` lấy được `offset_x` và `offset_y` nhưng không lấy thuộc tính `relativeFrom` trong `<wp:positionH>` và `<wp:positionV>`. Core không xác định được tọa độ (X, Y) đó tính từ mép giấy (`page`), mép lề (`margin`) hay tính từ đoạn văn neo ảnh (`paragraph`).


* **Nuốt ký tự điều khiển:** `processRunNode` trong `docx_paragraphs.cpp` bỏ qua các thẻ `<w:cr/>` (xuống dòng mềm), `<w:noBreakHyphen/>` (gạch nối không ngắt), `<w:sym/>` (ký tự đặc biệt/checkbox Wingdings).



---

### PHẦN 2: PHƯƠNG ÁN CẢI THIỆN TƯƠNG ỨNG

#### 1. Xử lý Phân đoạn & Khổ giấy

* **Bóc tách `sectPr` ngay trong luồng đoạn văn:** Trong `parseNodeIntoBlocks` (`docx_sections.cpp`), kiểm tra nếu thẻ `w:p/w:pPr/w:sectPr` tồn tại, tiến hành đóng gói đoạn văn đó đồng thời phát sinh một `InputSectionBreak` ngay tại vị trí đó trước khi xử lý đoạn tiếp theo.


* **Cô lập bản đồ quan hệ cho từng Header/Footer:** Khi xử lý file `headerX.xml` hoặc `footerX.xml`, reader phải đọc trực tiếp file `word/_rels/headerX.xml.rels` tương ứng để tạo ra `image_relationships_map` riêng biệt, không dùng chung bản đồ quan hệ của `document.xml`.


* **Đọc bổ sung cấu hình toàn cục:** Tạo hàm nạp `word/settings.xml` để trích xuất giá trị `defaultTabStop` (lưu vào biến môi trường layout) và kiểm tra cờ `evenAndOddHeaders` để truyền cho bộ điều phối phân trang.



#### 2. Dựng lưới và Viền Bảng

* **Bổ sung `insideH` và `insideV` vào cấu trúc `TableBorders`:** Nâng cấp struct `TableBorders` để lưu trữ 6 cạnh thay vì 4 cạnh. Trong `parseTableProperties`, đọc đầy đủ 2 node này. Khi truyền sang Core, nếu ô con không có viền riêng (`tcBorders`), Core sẽ tự động áp viền trong của bảng lên các cạnh giáp ranh giữa các ô.


* **Đồng bộ hóa lưới cột với `gridBefore`:** Trong `parseTable` (`docx_tables.cpp`), trước khi lặp qua các `w:tc`, đọc thẻ `<w:gridBefore w:val="N"/>` từ `w:trPr`. Khởi tạo giá trị `grid_column_index = N` thay vì mặc định bằng 0.


* **Bổ sung thuộc tính `cantSplit` cho dòng:** Đọc cờ `w:trPr/w:cantSplit` và lưu vào `TableRow::cant_split`. Tại Core layout, nếu chiều cao dòng vượt quá khoảng trống còn lại của trang mà `cant_split == true`, Core phải ngắt trang và đẩy nguyên cả dòng đó sang trang sau.



#### 3. Chuẩn hóa Định dạng Văn bản & Danh sách

* **Hoàn thiện chuỗi kế thừa Style gốc:** Trong `parseNodeIntoBlocks`, luôn gọi `styles_definition.applyParagraphStyleBase` kể cả khi `paragraph_style_id` rỗng (truyền ID rỗng hoặc style "Normal") để luôn kích hoạt nạp `default_paragraph_properties_node_` từ `docDefaults`.


* **Bổ sung thuộc tính thụt lề phải:** Trong `parseParagraphPropertiesInto`, đọc thêm thuộc tính `w:right` từ `<w:ind>` và lưu vào `format.indent_right_in_points`.


* **Tách Run chứa ngắt trang cứng:** Không dùng cờ gộp `page_break_after` cho cả đoạn nữa. Khi bắt gặp `<w:br w:type="page"/>` trong `processRunNode`, đẩy một run đặc biệt mang thuộc tính `is_page_break = true` trực tiếp vào danh sách `text_runs` để Core ngắt trang đúng vị trí token xuất hiện.


* **Xử lý danh sách chuẩn xác:** Đọc thuộc tính `<w:suff>` từ `NumberingLevel` (phân loại `tab`, `space`, `nothing`). Giữ nguyên bullet text không tự động cộng chuỗi. Lưu font định dạng của level (`w:lvl/w:rPr/w:rFonts`) vào struct `NumberingLevel` để Core gán đúng font cho ký tự đầu dòng.



#### 4. Hình ảnh & Ký tự

* **Đọc hệ quy chiếu tọa độ ảnh nổi:** Trong `processRunNode`, đọc thêm thuộc tính `relativeFrom` của `<wp:positionH>` và `<wp:positionV>` (các giá trị: `column`, `margin`, `page`) và lưu vào `InputImage`.


* **Bổ sung bộ bóc tách ký tự Run:** Mở rộng vòng lặp con trong `processRunNode`: chuyển `<w:cr/>` thành ký tự `\n`, chuyển `<w:noBreakHyphen/>` thành ký tự non-breaking hyphen (`\u2011`), đọc ký hiệu `<w:sym>` chuyển thành mã unicode tương ứng.



---

### PHẦN 3: NHỮNG THỨ CẦN SỬA NGAY ĐỂ TEST CƠ BẢN ỔN ĐỊNH

Để chạy test cơ bản đạt yêu cầu (chữ canh đúng như Word, bảng hiện rõ viền lưới, ảnh đặt đúng chỗ), các đầu việc cần ưu tiên sửa ngay lập tức gồm:



| Thứ tự ưu tiên | Hạng mục cần xử lý | File liên quan | Mục đích kỹ thuật |
| --- | --- | --- | --- |
| **0 (Gấp nhất)** | **Gỡ bẫy nuốt Combo Box / Content Control (`w:sdt`)** | `docx_paragraphs.cpp`, `docx_sections.cpp`<br> | Xóa bỏ ngay dòng chặn `if (sdt_properties && sdt_properties.child("w:placeholder"))`. Bắt buộc chui thẳng vào thẻ `w:sdtContent` để bốc toàn bộ text run bên trong ra hiển thị. Cứu sống toàn bộ nội dung đã chọn của Combo Box trên biểu mẫu.

 |
| **1** | **Áp dụng `docDefaults` cho mọi đoạn văn** | `docx_sections.cpp`<br> | Sửa điều kiện gọi `applyParagraphStyleBase` để các đoạn không có `w:pStyle` vẫn nhận font size, line spacing mặc định từ `docDefaults`. Chữ không bị nhảy font hay cỡ chữ lung tung.

 |
| **2** | **Bổ sung đọc lề phải (`w:ind w:right`)** | `docx_styles.cpp`<br> | Đọc giá trị `w:right` từ `<w:ind>` sang `format.indent_right_in_points`. Core sẽ wrap dòng chữ chính xác theo biên phải của Word thay vì tràn mép giấy.

 |
| **3** | **Đọc viền trong của bảng (`insideH`, `insideV`)** | `docx_tables.cpp`<br> | Bổ sung đọc 2 thẻ này trong `parseTableProperties` và gán kế thừa viền cho các cell không có `tcBorders`. Đảm bảo bảng biểu hiện đầy đủ lưới kẻ ô ngang dọc chứ không bị rỗng ruột.

 |
| **4** | **Sửa lệch cột bảng với `gridBefore**` | `docx_tables.cpp`<br> | Đọc `<w:gridBefore>` trong `w:trPr` để khởi tạo `grid_column_index`. Tránh vỡ cấu trúc cột và sửa triệt để việc tính toán sai lệch của gộp ô dọc (`vMerge`).

 |
| **5** | **Đọc hệ quy chiếu `relativeFrom` cho ảnh nổi** | `docx_paragraphs.cpp`<br> | Bóc thuộc tính `relativeFrom` của `wp:positionH` và `wp:positionV`. Giúp Core tính tọa độ gốc chính xác từ lề giấy (margin) hay mép trang (page), ảnh không bị bay mất tích.

 |
| **6** | **Tách độc lập `rels` cho Header/Footer** | `docx_reader.cpp`<br> | Nạp đúng file `.rels` tương ứng của từng header/footer part. Đảm bảo logo bệnh viện hoặc ảnh tiêu đề trên đầu trang không bị load nhầm hay văng lỗi.

 |

---

### Điểm mấu chốt của mục Ưu tiên 0:

* Trong file Word biểu mẫu, chỗ bác sĩ chọn kết quả chẩn đoán thực chất là một thẻ Content Control bọc quanh đoạn text kết quả:
```xml
<w:sdt>
  <w:sdtPr>
    <w:comboBox>...</w:comboBox>
    <w:placeholder>...</w:placeholder>
  </w:sdtPr>
  <w:sdtContent>
    <w:r><w:t>Biểu mô tuyến CTC</w:t></w:r>
  </w:sdtContent>
</w:sdt>

```


* Hiện tại code của mày hễ thấy node có tên `w:sdt` mà bên trong có con mang tên `w:placeholder` là nó `return` hoặc `continue` bỏ chạy mất dép.


* Chỉ cần tháo đúng cái chốt chặn đó ra, cho hàm đệ quy mò vào trong `<w:sdtContent>` là cái chữ `"Biểu mô tuyến CTC"` lập tức lọt vào tay Core và in thẳng lên PDF ngon lành.



Đưa con hàng này lên đầu danh sách rồi đó, giờ mày muốn thông nòng mục 0 này trước luôn hay xử lý song song với phần viền bảng `insideH`/`insideV`?