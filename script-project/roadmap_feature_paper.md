Tao tổng hợp lại toàn bộ ý tưởng và mục tiêu làm cái **Academic Paper Engine** cho mày nè. Bản roadmap này tập trung hoàn toàn vào các tính năng độc quyền cho dân viết báo khoa học, làm luận văn và nghiên cứu sinh — từ việc xử lý công thức toán Word chuẩn chuẩn mực cho tới cái "Killer Feature" tự đọc LaTeX gõ lụi trong text.

Mày copy nguyên văn đoạn dưới đây dán vô tệp `roadmap_feature_paper.md` nha:

---

# 🎓 ROADMAP: ACADEMIC & PAPER ENGINE EXTENSION

> **Tầm nhìn phân hệ:** Biến Engine chuyển đổi DOCX sang PDF thành một công cụ tối ưu chuyên biệt cho tài liệu học thuật, báo khoa học (Paper IEEE/ACM/Elsevier) và luận văn. Giúp văn bản xuất ra đạt độ chính xác và thẩm mỹ cao như biên dịch trực tiếp từ Overleaf/LaTeX.

---

## 📌 BẢNG MỤC TIÊU CỐT LÕI (CORE GOALS)

* **Xử lý Toán học Đa nguồn (Hybrid Math Pipeline):** Hỗ trợ song song cả công thức toán chính quy của Word (OMML) lẫn chuỗi mã LaTeX do người dùng gõ trực tiếp vào văn bản.
* **Định dạng Chuẩn Tòa báo (Academic Layout Compliance):** Hỗ trợ dàn trang 2 cột (Multi-column), quản lý chú thích chân trang (Footnotes) và canh chỉnh hình ảnh/bảng biểu kèm chú thích (Captions).
* **Độ phân giải Vector cao:** Toàn bộ ký hiệu toán và đồ thị khoa học xuất ra PDF ở dạng đường nét Vector, không bị vỡ ảnh khi phóng to.

---

## 🔬 PHASE 1: CHUYỂN ĐỔI TOÁN OMML SANG LATEX (WORD NATIVE MATH)

Dành cho những tài liệu sử dụng trình soạn thảo công thức toán gốc của Microsoft Word (`Alt + =`).

```
[MÃ OMML WORD] (<m:oMath>)
       │
       ▼ (Bóc thẻ XML bằng Reader)
[CHUỖI OMML THÔ]
       │
       ▼ (Chạy qua bộ lọc XSLT: omml2latex.xsl)
[CHUỖI LATEX CHUẨN]
       │
       ▼ (Nạp vào MicroTeX Engine)
[KHỐI VECTƠ BẢN IN PDF]

```

### 1.1. Bóc tách và Chuyển đổi Cấu trúc (Transpilation Pipeline)

* [ ] **Bóc tách thẻ lõi:** Reader quét và trích xuất nguyên khối XML trong các thẻ `<m:oMath>` (Inline Math) và `<m:oMathPara>` (Display Math).
* [ ] **Tích hợp XSLT Processor:** Nhúng thư viện `pugixml` / `libxslt` để chuyển đổi tự động từ OMML sang chuỗi mã LaTeX thông qua file cấu hình `omml2latex.xsl`.

### 1.2. Render Toán Vector với MicroTeX Engine

* [ ] **Nhúng thư viện MicroTeX (C++ Native):** Chuyển giao chuỗi LaTeX đã chuyển đổi cho MicroTeX để vẽ công thức thành các đường nét Vector.
* [ ] **Tính toán Đóng hộp 2D (Math Bounding Box):**
* Đo đạc chính xác 3 thông số: Chiều rộng (`width`), Chiều cao (`height`) và Trục chân chữ (`baseline_offset`).
* Trả về dữ liệu cho `PageManager` xử lý như một khối hình ảnh đặc biệt (`InputMathBlock`).



---

## ⚡ PHASE 2: THUẬT TOÁN TỰ ĐỘNG BẮT LATEX THÔ (KILLER FEATURE)

Giải pháp tối thượng cho dân viết paper lười tạo công thức Word, chuyên gõ lụi chuỗi LaTeX trực tiếp vào văn bản thô.

### 2.1. Bộ Tiền Xử Lý Chuỗi (Pre-processing Regex Scanner)

* [ ] **Phân loại ký hiệu phân cách (Delimiters):**
* **Inline Math (Công thức cùng dòng):** Nhận diện các chuỗi kẹp giữa `$ ... $` hoặc `\( ... \)`.
* **Display Math (Công thức riêng dòng, canh giữa):** Nhận diện các chuỗi kẹp giữa `$$ ... $$` hoặc `\[ ... \]`.


* [ ] **Thuật toán Chẻ nhỏ `InputTextRun`:**
* Quét đoạn văn bản thô, tự động tách một `InputTextRun` ban đầu thành chuỗi danh sách kết hợp: `[TextRun] -> [InputMathBlock] -> [TextRun]`.



### 2.2. Cơ chế An toàn & Công tắc CLI (Anti-False-Positive)

* [ ] **Tránh bẫy ký tự tiền tệ (`$`):** Thiết lập quy tắc Regex nghiêm ngặt để không nhận diện nhầm các con số tài chính (Ví dụ: `$100` hoặc `$200`).
* [ ] **Công tắc kích hoạt `--detect-latex`:**
* Cung cấp flag tùy chọn khi chạy chương trình:
* `DocxToPdfConverter --real paper.docx --detect-latex` (Bật quét LaTeX thô).
* Bỏ qua cờ này nếu chuyển đổi tài liệu văn phòng thông thường.





---

## 📐 PHASE 3: DÀN TRANG HỌC THUẬT NÂNG CAO (ACADEMIC LAYOUT)

Hoàn thiện các thành phần bổ trợ bắt buộc phải có trong một bài báo khoa học.

### 3.1. Phân đoạn Nhiều cột (`Multi-Column Flow`)

* [ ] Read thẻ `<w:cols>` trong `w:sectPr` để chia trang giấy thành 2 hoặc 3 cột.
* [ ] Cập nhật `PageManager` hỗ trợ nhảy tọa độ $X$ theo từng cột: Khi con trỏ $Y$ chạm lề dưới của Cột 1, nó sẽ tự động nhảy lên đỉnh của Cột 2 trước khi sang trang mới.

### 3.2. Quản lý Chú thích Chân trang (`Footnotes & Endnotes`)

* [ ] Bóc tách tệp `footnotes.xml`.
* [ ] Tự động tính toán và đặt các ký hiệu chỉ mục nhỏ trên đầu chữ (`[1]`, `[2]`).
* [ ] Dành riêng vùng không gian ở lề đáy trang ($Y_{\text{bottom}}$) để đẩy toàn bộ nội dung chú thích xuống dưới cùng.

### 3.3. Căn chỉnh Hình ảnh & Bảng biểu Khoa học (`Captions & Floating Objects`)

* [ ] Tự động gom nhóm Hình ảnh/Bảng biểu với đoạn văn Chú thích (`Figure 1: ...`, `Table 1: ...`) bên dưới, đảm bảo Hình và Chú thích không bị tách rời sang 2 trang khác nhau (Keep with next).

---

## 📈 TIẾN ĐỘ THỰC HIỆN TỔNG THỂ

| Tính năng Paper | Trạng thái | Module chịu trách nhiệm |
| --- | --- | --- |
| **Regex Scan LaTeX thô trong Text** | 🔴 **0%** | `TextLayoutCalculator` |
| **Tích hợp MicroTeX Engine** | 🔴 **0%** | `CoreLogic / External Lib` |
| **Chuyển đổi OMML $\rightarrow$ LaTeX (XSLT)** | 🔴 **0%** | `Readers / DocxReader` |
| **Chia 2 cột bài báo (`w:cols`)** | 🔴 **0%** | `PageManager` |
| **Chú thích chân trang (`footnotes.xml`)** | 🔴 **0%** | `PageManager & Readers` |

---

*Roadmap này là phân hệ mở rộng chuyên biệt, chạy trên nền tảng Core Layout Engine 2D của dự án.*