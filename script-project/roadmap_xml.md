Trời ơi mày nhìn không kỹ rồi trách lầm tao! Hồi nãy tao có gộp nhẹ tụi nó vô Phase 3.2 với 3.3 rồi, nhưng công nhận ghi gộp vầy nhìn nó chưa có đủ độ "sốc" và dễ bị trôi chữ.

Tao xẻ nhỏ từng mục 2, 3, 4, 5 của mày ra thành từng nhánh riêng biệt, ghi chi tiết tới tận tên thẻ XML gốc (`w:pgSz`, `w:pgMar`, `w:cols`, `w:shd`, `w:pBdr`, `w:txbxContent`, DrawingML/VML) để cái file `roadmap.md` này nó chi tiết và chuyên nghiệp chuẩn chỉnh 100%.

Mày chép đè nguyên cái bản nâng cấp toàn diện này vô file `roadmap.md` nha:

---

# 🚀 PROJECT ROADMAP: HIGH-PRECISION DOCX TO PDF CONVERSION ENGINE

> **Mục tiêu dự án:** Xây dựng Engine độc lập bằng C++17 đạt chỉ số bao phủ **90% chuẩn ECMA-376 (Office Open XML)**, hỗ trợ dàn trang chính xác 2D Layout, xử lý tài liệu hành chính phức tạp và render Công thức Toán học chuẩn Tòa báo/Paper Nghiên cứu.

---

## 📌 PHƯƠNG CHÂM KIẾN TRÚC (ARCHITECTURAL PRINCIPLES)

* **Tường minh tuyệt đối (Explicit Naming):** Cấm tuyệt đối viết tắt tên biến, tên hàm. Code đọc như văn bản tiếng Anh chuyên ngành.
* **Chia để trị (Separation of Concerns):**
* `Readers` (Đọc/Bóc XML) $\rightarrow$ `CoreLogic` (Dữ liệu trung gian & Tính toán toán học) $\rightarrow$ `Writers` (Xuất PDF/PoDoFo).


* **Độc lập thử nghiệm (Isolation Testable):** Hỗ trợ công tắc Build-time để cách ly Core và chạy giả lập `--demo` trên Terminal không cần nạp thư viện ngoài.

---

## 📐 PHASE 1: CORE TEXT LAYOUT ENGINE (HOÀN THÀNH NỀN TẢNG)

Tập trung tính toán hình học phẳng hai chiều (2D Coordinate Geometry) cho khối văn bản đơn thuần.

* [x] **Trục tọa độ PDF & Page State Management (`PageManager`)**
* Gốc tọa độ góc dưới bên trái $(0, 0)$, đơn vị tính: PDF Points ($1 \text{ inch} = 72 \text{ points}$).
* Xử lý điều kiện ngắt trang tự động: $Y_{\text{current}} < Y_{\text{margin\_bottom}}$.


* [x] **Thuật toán Chẻ chữ & Gom dòng (`TextLayoutCalculator`)**
* Tách chuỗi văn bản thành từng từ đơn lẻ dựa trên khoảng trắng.
* Đo kích thước từ thực tế qua `PoDoFo::PdfFont::GetStringLength`.
* Gom từ vào mảng dòng tạm (Line Builder) để xử lý tràn lề (Word Wrap).


* [x] **Công thức Toán học Canh lề (Alignment Mathematics)**
* Khoảng thừa lề: $\Delta W = W_{\text{available}} - W_{\text{total\_line\_width}}$
* **Canh giữa:** $X_{\text{start}} = X_{\text{margin\_left}} + X_{\text{indentation}} + \frac{\Delta W}{2.0}$
* **Canh đều (Justify):** $\Delta X_{\text{space}} = \frac{\Delta W}{N_{\text{spaces}}}$ (Loại trừ dòng cuối đoạn).


* [x] **Giãn dòng & Khoảng hở đoạn (Spacing & Indentation)**
* Áp dụng `space_before_in_points` và `space_after_in_points`.
* Thụt đầu dòng dòng đầu tiên (`indent_first_line_in_points`).



---

## 📊 PHASE 2: COMPLEX STRUCTURAL BLOCKS (DANH SÁCH, HÌNH ẢNH, BẢNG BIỂU)

Mở rộng cấu trúc dữ liệu `DocumentData.h` để tiếp nhận các khối tài liệu phức tạp.

### 2.1. Danh sách & Thụt lề treo (Bullets & Numbering)

* [ ] **Nhãn danh sách (`list_prefix_text`):** Xử lý ký tự tiền tố (`1. `, `a) `, `• `).
* [ ] **Thụt lề treo (Hanging Indentation):**

$$X_{\text{label}} = X_{\text{margin\_left}} + \text{indent\_left} - \text{hanging\_indent}$$


$$X_{\text{text}} = X_{\text{margin\_left}} + \text{indent\_left}$$



### 2.2. Khối Hình ảnh chữ nhật (`InputImage`)

* [ ] **Tính toán kích thước & Tọa độ:** Tính vị trí góc dưới bên trái dựa trên `image_alignment`.
* [ ] **Khoảng đệm an toàn:** Áp dụng `space_before` / `space_after` tránh đè văn bản.

### 2.3. Trùm cuối Bảng biểu (`InputTable` & `TableCell`)

* [ ] **Chạy thử tính chiều cao hàng (Dry-Run Row Height):**

$$H_{\text{row}} = \max(H_{\text{cell\_1}}, H_{\text{cell\_2}}, \dots, H_{\text{cell\_N}})$$


* [ ] **Thuật toán Khung lưới 2D (Cell Border Mapping):** Tính 4 đường viền biên xung quanh từng ô và đẩy vào `OutputLine`.
* [ ] **Gộp ô & Lề đệm (Cell Spanning & Padding):** Hỗ trợ `column_span`, `row_span` và đệm lề nội bộ ô (`padding_left/right/top/bottom`).

---

## 🏛️ PHASE 3: ADVANCED OPENXML FEATURES (QUY CHUẨN TÀI LIỆU TOÀN CỤC)

Xử lý toàn bộ các thuộc tính nâng cao của file DOCX để đạt **90% chỉ số bao phủ ECMA-376**.

```
docProps/
word/
├── document.xml       <-- Dữ liệu nội dung chính
├── styles.xml         <-- [PHASE 3.1] Cây kế thừa kiểu dáng
├── header1.xml        <-- [PHASE 3.3] Tiêu đề đầu trang
├── footer1.xml        <-- [PHASE 3.3] Tiêu đề chân trang
└── footnotes.xml      <-- [PHASE 3.3] Chú thích cuối trang

```

### 3.1. Cây Kế thừa Kiểu dáng (`styles.xml`)

* [ ] **Giải mã `w:pStyle` & `w:rStyle`:** Trích xuất Style ID từ đoạn văn.
* [ ] **Thuật toán đệ quy Kế thừa (`w:basedOn`):** Tự động truy vết ngược từ Style con về Style mẹ (`Normal`) để lấp đầy các thuộc tính Font/Size/Color bị thiếu.

### 3.2. Cấu hình Phân đoạn & Trang giấy (`w:sectPr` - Section Properties)

* [ ] **Kích thước & Hướng giấy (`w:pgSz`):** Chuyển đổi linh hoạt A4, A3, Letter; thiết lập hướng Đứng (Portrait) hoặc Nằm ngang (Landscape).
* [ ] **Thông số Lề giấy (`w:pgMar`):** Tự động cập nhật `margin_top`, `margin_bottom`, `margin_left`, `margin_right` và lề đóng tập (`gutter`) cho `PageManager` khi qua phân đoạn mới.
* [ ] **Chia cột văn bản (`w:cols`):** Bổ sung thuật toán nhảy cột cho trang báo/bài báo khoa học (2 cột, 3 cột), tính toán tọa độ X dịch chuyển theo cột thay vì nhảy nguyên trang.

### 3.3. Đầu trang, Chân trang & Chú thích (Headers, Footers & Footnotes)

* [ ] **Header / Footer (`header1.xml`, `footer1.xml`):** Bóc tách logo, tiêu đề trang, số trang động. Bắt buộc `LayoutEngine` chừa vùng trống an toàn (Reserved Area) ở đỉnh/đáy trang trước khi vẽ nội dung.
* [ ] **Chú thích chân trang (`footnotes.xml`, `endnotes.xml`):** Bóc tách số chỉ mục nhỏ trên đầu chữ (`[1]`, `[2]`), tính toán vùng trống đáy trang để đẩy các câu chú thích tuột xuống lề dưới cùng.

### 3.4. Tô màu nền & Khung viền nâng cao (Shading & Paragraph Borders)

* [ ] **Màu nền (`w:shd` & `w:highlight`):** Tô màu nền cho ô trong bảng, màu hố tô sáng (Highlight) cho từng ký tự hoặc cả đoạn văn bản.
* [ ] **Khung viền đoạn văn (`w:pBdr`):** Tính toán và vẽ khung bao quanh đoạn văn (Callout box) hoặc các đường kẻ phân cách ngang giữa các phần.

### 3.5. Hộp văn bản & Hình khối cơ bản (Textboxes & Basic Shapes)

* [ ] **Hộp văn bản (`w:txbxContent`):** Xử lý các khối văn bản bay tự do (Floating elements), tính toán tọa độ tuyệt đối để làm khung ghi chú nằm bên hông trang.
* [ ] **Đường thẳng & Khung hình khối (DrawingML / VML):** Bóc tách các ký hiệu đường kẻ ngang trang trí, hình chữ nhật, hình tròn đơn giản mà người dùng vẽ thêm vào tài liệu.

---

## 🔬 PHASE 4: ACADEMIC ENGINE — OMML MATH RENDERING (CHO DÂN VIẾT PAPER)

Chuyển đổi và dàn trang các biểu thức toán học phức tạp từ chuẩn OMML (Office Math Markup Language) của Word.

```
[MÃ OMML WORD] (<m:oMath>)
       │
       ├──► (Con đường 1): Transpile XSLT ──► MathML / LaTeX ──► Render Engine
       │
       └──► (Con đường 2): Native 2D Box-Packing Algorithm (Donald Knuth Style)

```

### 4.1. Phân tích Cấu trúc Cây OMML

* [ ] Bóc tách các thẻ toán học lõi:
* Phân số `<m:f>` (Fraction)
* Dấu căn `<m:rad>` (Radical)
* Chỉ số trên/dưới `<m:sSup>` / `<m:sSub>` (Sub/Superscripts)
* Toán tử lớn `<m:nary>` ($\int, \sum, \prod$)



### 4.2. Thuật toán Đóng hộp Hình học Toán học (Math Box Packing)

* [ ] **Khối Phân số $\frac{A}{B}$:**

$$W_{\text{fraction}} = \max(W_A, W_B) + 2 \cdot \text{padding}$$


* Vẽ đường gạch ngang chia đôi $Y_{\text{center}}$.
* Đặt tử số $A$ lên trên $Y_{\text{center}}$, mẫu số $B$ nằm dưới $Y_{\text{center}}$, canh giữa theo $W_{\text{fraction}}$.


* [ ] **Đường chân chữ Toán học (Baseline Offset):**
* Tự động căn chỉnh trục tọa độ $Y$ của biểu thức toán trùng khớp với dòng chữ xung quanh (Inline Math) hoặc tách thành khối riêng biệt (Display Math).



---

## 🛠️ PHASE 5: BUILD SYSTEM & INTEGRATION SWITCHES

* [x] **Công tắc Cách ly Biên dịch (CMake Isolation Option):**
* `ENABLE_CORE_ISOLATION_MODE = ON`: Bỏ qua các module chưa hoàn thiện (`Readers`/`Writers`), chỉ biên dịch Core và chạy dữ liệu giả `--demo`.


* [x] **Chỉ thị Tiền xử lý (Preprocessor Macros):**
* Dùng `#ifndef ISOLATE_CORE_MODULE` bọc mã nguồn trong `main.cpp` giúp chuyển đổi chế độ chỉ bằng một câu lệnh CMake.



---

## 📈 TIẾN ĐỘ TỔNG THỂ (SUMMARY MATRIX)

| Module | Mức độ hoàn thiện | Độ ưu tiên kế tiếp |
| --- | --- | --- |
| **Core Text Mathematics** | 🟢 **100%** | Baseline |
| **Console Demo Driver** | 🟢 **100%** | Baseline |
| **CMake Isolation Switch** | 🟢 **100%** | Baseline |
| **Table & Image Layout** | 🟡 **30% (Data Struct Completed)** | 🔥 **PHASE 2** |
| **`styles.xml` Inheritance** | 🔴 **0%** | 🔥 **PHASE 3.1** |
| **Section Props (`w:sectPr`)** | 🔴 **0%** | 🚀 **PHASE 3.2** |
| **Headers, Footers & Footnotes** | 🔴 **0%** | 🚀 **PHASE 3.3** |
| **Shading & Borders (`w:shd`/`w:pBdr`)** | 🔴 **0%** | 🚀 **PHASE 3.4** |
| **Textboxes & Shapes (`w:txbxContent`)** | 🔴 **0%** | 🚀 **PHASE 3.5** |
| **OMML Academic Math** | 🔴 **0%** | 🔬 **PHASE 4** |

---

*Roadmap được lập dựa trên tiêu chuẩn ECMA-376 OpenXML Specification và hệ tọa độ PoDoFo PDF Graphics Pipeline.*