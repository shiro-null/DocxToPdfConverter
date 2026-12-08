# DocxToPdfConverter (`tool_pdf`)

Bộ công cụ dòng lệnh **C++17** chuyển đổi trực tiếp tài liệu Microsoft Word (`.docx`) sang PDF (`.pdf`) hoàn toàn **offline**, tự phân tích định dạng OpenXML (ECMA-376), tự đo chữ bằng FreeType/HarfBuzz và tự tính toán dàn trang 2D mà không cần cài đặt Microsoft Word hay LibreOffice.

> **Tải bản dựng sẵn (Beta 0.1):** [**GitHub Releases (Latest)**](https://github.com/shiro-null/covert_pdf/releases/latest)
> - **Windows (x64):** `DocxToPdfConverter-windows-x64.zip` (đã đóng gói sẵn `DocxToPdfConverter.exe` và thư mục `assets/fonts/`)
> - **Linux (x64):** `DocxToPdfConverter-linux-x64.tar.gz` (đã đóng gói sẵn `DocxToPdfConverter` và thư mục `assets/fonts/`)

---

## 1. Hướng dẫn chạy nhanh (Quick Start)

Các gói phát hành dựng sẵn đã đi kèm đầy đủ thư mục phông chữ dự phòng `assets/fonts/`. Khi giải nén, giữ nguyên cấu trúc thư mục để tệp thực thi nằm cùng cấp với `assets/fonts/`.

### Trên Windows (PowerShell hoặc CMD)

1. Giải nén `DocxToPdfConverter-windows-x64.zip` và mở PowerShell tại thư mục chứa `DocxToPdfConverter.exe`:

```powershell
# Chuyển đổi một tệp .docx thật (PDF xuất cùng thư mục với tệp nguồn)
.\DocxToPdfConverter.exe --real "C:\DuongDan\ho_so.docx"

# Chỉ định đường dẫn PDF đầu ra và tệp log tùy chọn
.\DocxToPdfConverter.exe --real "C:\DuongDan\ho_so.docx" -o "C:\XuatRa\ho_so.pdf" --log "C:\XuatRa\run.log"

# Chạy chế độ demo tạo tệp PDF A4 mẫu (.\demo_output.pdf) để kiểm tra nhanh môi trường
.\DocxToPdfConverter.exe --demo
```

### Trên Linux (Terminal)

1. Giải nén `DocxToPdfConverter-linux-x64.tar.gz` và chạy trực tiếp:

```bash
tar -xzf DocxToPdfConverter-linux-x64.tar.gz
cd DocxToPdfConverter

# Chuyển đổi một tệp .docx thật (tự tạo /duong/dan/ho_so.pdf cạnh tệp nguồn)
./DocxToPdfConverter --real "/duong/dan/ho_so.docx"

# Chỉ định đường dẫn PDF đầu ra, chính sách thiếu phông và tệp log
./DocxToPdfConverter --real "/duong/dan/ho_so.docx" -o "/tmp/ho_so.pdf" --missing-font-policy substitute --log "/tmp/run.log"

# Chạy chế độ demo tạo tệp ./demo_output.pdf
./DocxToPdfConverter --demo
```

### Tham số dòng lệnh (`main.cpp`)

| Tùy chọn | Bắt buộc / Mặc định | Mô tả |
| :--- | :--- | :--- |
| `--real <input.docx>` | Chọn 1 trong 2 chế độ | Chuyển đổi tệp `.docx` thực tế sang PDF. Nếu không truyền `-o`, tệp PDF đầu ra được lưu cạnh tệp `.docx` nguồn với phần mở rộng `.pdf`. |
| `--demo` | Chọn 1 trong 2 chế độ | Chạy kịch bản mẫu dựng sẵn để kiểm tra pipeline Core $\rightarrow$ Writer (mặc định xuất `./demo_output.pdf`). |
| `-o`, `--output <output.pdf>` | Tùy chọn | Chỉ định đường dẫn tệp PDF đầu ra. |
| `--missing-font-policy <chính sách>` | Mặc định: `substitute` | Cách xử lý khi thiếu phông chữ gốc: `substitute` (thay thế bằng phông đồng kích thước / dự phòng kèm cảnh báo) hoặc `reserve-blank` (chừa khoảng trống đúng kích thước tại vị trí thiếu phông/glyph). |
| `--log <log_file.log>` | Mặc định trong thư mục tạm | Ghi nhật ký thực thi chi tiết. Mặc định lưu tại `<temp_dir>/docx_to_pdf_execution.log` (ví dụ `/tmp/docx_to_pdf_execution.log` trên Linux, `%TEMP%\docx_to_pdf_execution.log` trên Windows). |
| `-h`, `--help` | Tùy chọn | Hiển thị hướng dẫn sử dụng dòng lệnh và thoát với mã `0`. |

> [!NOTE]
> **Quy tắc mã thoát (Exit Code):** Chương trình trả về `0` khi tạo PDF thành công; trả về `1` khi thiếu/sai tham số CLI, không tìm thấy tệp `.docx`, tệp đầu vào bị hỏng/vi phạm bảo mật (ZIP/XML), hoặc phát sinh lỗi `Critical` ở Core/Writer (**không** tạo tệp PDF trắng khi đầu vào lỗi).

### Cơ chế phông chữ & Tệp phát sinh khi chạy

* **`assets/fonts/` (chỉ đọc):** Công cụ tự tìm `assets/fonts/` theo vị trí tệp thực thi (`<exe_dir>/assets/fonts`, `../assets/fonts`, `../../assets/fonts`) trước thư mục làm việc hiện tại (`current_path`), vì vậy có thể gọi công cụ từ bất kỳ thư mục làm việc nào mà không phát sinh thư mục rác ngoài ổ đĩa.
* **Bộ nhớ đệm phông chữ (`font_catalog_cache.txt`):** Được tạo tự động trong thư mục cache chuẩn của người dùng bằng cơ chế ghi tạm + đổi tên nguyên tử:
  * **Windows:** `%LOCALAPPDATA%\DocxToPdfConverter\font_catalog_cache.txt`
  * **Linux:** `$XDG_CACHE_HOME/DocxToPdfConverter/font_catalog_cache.txt` (mặc định `~/.cache/DocxToPdfConverter/font_catalog_cache.txt`)
  * **macOS:** `~/Library/Caches/DocxToPdfConverter/font_catalog_cache.txt`
  * *(Dự phòng: `<temp_dir>/DocxToPdfConverter/font_catalog_cache.txt`)*
* **Tự làm mới cache:** Nếu cache cũ trên đĩa thiếu phông gốc được tài liệu yêu cầu, công cụ tự động quét lại phông hệ điều hành **1 lần** để cập nhật danh bạ mới.
* **Thư mục giải nén ảnh tạm:** Khi `.docx` có nhúng hình ảnh, tài nguyên `media/` được trích vào thư mục tạm cô lập theo tiến trình (`<temp_dir>/d2p_media_<pid>_<timestamp>_<seq>`) và tự động xóa sạch qua RAII sau khi hoàn tất, an toàn khi chạy nhiều tiến trình song song.

---

## 2. Hướng dẫn tự biên dịch từ mã nguồn (Build from Source)

### Yêu cầu môi trường

* Trình biên dịch hỗ trợ **C++17** (GCC/Clang trên Linux hoặc Visual Studio 2022 MSVC trên Windows).
* **CMake $\ge 3.15$** và **Ninja** (khuyên dùng trên Linux).
* **vcpkg** đã cấu hình biến môi trường `VCPKG_ROOT` (hoặc cài đặt tại `$HOME/vcpkg` để dùng với preset Linux). Trên Linux, nếu vcpkg tự biên dịch các thư viện phụ thuộc từ nguồn, cần cài sẵn các công cụ nền: `autoconf`, `automake`, `bison`, `flex`, `libtool`, `nasm`, `ninja-build`, `perl`, `pkg-config`.

### Biên dịch và chạy kiểm thử trên Linux

```bash
# Cấu hình bản Release bằng vcpkg và bật bộ kiểm thử
cmake -S . -B build_release \
  -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" \
  -DBUILD_TESTING=ON

# Biên dịch toàn bộ ứng dụng và 6 target kiểm thử
cmake --build build_release --parallel

# Chạy kiểm thử tự động
ctest --test-dir build_release --output-on-failure
```

*(Hoặc dùng preset sẵn có trong [CMakePresets.json](CMakePresets.json): `cmake --preset linux-debug && cmake --build --preset linux-build` tạo cấu hình Debug tại `build-linux/`.)*

### Biên dịch và chạy kiểm thử trên Windows (PowerShell)

```powershell
# Cấu hình bằng Visual Studio 2022 (x64) và vcpkg
cmake -S . -B build_release `
  -G "Visual Studio 17 2022" `
  -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DBUILD_TESTING=ON

# Biên dịch bản Release
cmake --build build_release --config Release --parallel

# Chạy kiểm thử tự động
ctest --test-dir build_release -C Release --output-on-failure
```

*(Hoặc dùng preset `windows-debug` / `windows-build` trong [CMakePresets.json](CMakePresets.json).)*

### Các bộ kiểm thử CTest (`CMakeLists.txt`)

| Target | Phạm vi kiểm định |
| :--- | :--- |
| `WriterTests` | Kiểm định `OutputContractValidator`, `PageRenderPlanner`, xuất PDF tiếng Việt UTF-8/ảnh và tài liệu lớn 100 trang. |
| `CoreNormalizerTests` | Kiểm thử Pha 1 (`DocumentNormalizer` và các pass chuẩn hóa/chặn lỗi đầu vào). |
| `CoreMeasurerTests` | Kiểm thử Pha 2 (`LayoutMeasurer`, tích hợp thật FreeType/HarfBuzz và `FontCatalogResolver`). |
| `CorePaginatorTests` | Kiểm thử Pha 3 (`LayoutPaginator`, quy tắc giữ dòng/ngắt trang, bảng nhiều trang). |
| `CoreEmitterTests` | Kiểm thử Pha 4 (`LayoutEmitter`, thay thế trường động, tọa độ tuyệt đối và đường viền/nền). |
| `CoreVisualHarness` | Bộ kiểm thử trực quan cô lập 4 pha Core (Mock SVG/HTML + kiểm tra bất biến hình học tại `test_data/visual_reports/`). |

---

## 3. Kiến trúc 3 tầng & Bảo mật

Dự án tách bạch hoàn toàn trách nhiệm giữa phân tích tài liệu nguồn, tính toán dàn trang và xuất PDF thông qua hợp đồng dữ liệu trung lập trong [DocumentData.h](include/core/d2p/DocumentData.h):

```mermaid
flowchart LR
    DOCX["Tệp .docx\n(OPC / OpenXML)"] --> Reader["Tầng 1: DocumentReaders\n(miniz + pugixml)"]
    Reader -->|"CoreLogic::DocumentDataInput"| Core["Tầng 2: CoreLogic\n(4 pha dàn trang & FreeType/HarfBuzz)"]
    Core -->|"CoreLogic::DocumentDataOutput"| Writer["Tầng 3: DocumentWriters\n(PoDoFo + Atomic Sink)"]
    Writer --> PDF["Tệp .pdf"]
```

### Tầng 1 — Reader (`DocumentReaders`)
* Giải nén gói `.docx` trên RAM bằng `miniz`; phân giải chính xác đường dẫn gốc từ `_rels/.rels` (`/officeDocument`) và `word/_rels/document.xml.rels` (`/styles`, `/numbering`, `/settings`, `/theme`), loại trừ nhánh `glossary/` để tránh trộn style từ Building Blocks.
* Tích hợp kiểm soát an toàn ngay trước khi giải nén: chặn **Zip Slip** (từ chối `..`, `\0`, đường dẫn tuyệt đối, phân đoạn chứa `:`), chặn **Zip Bomb** (giới hạn tối đa `10,000` entry, đơn tệp $\le 256\text{ MB}$, tổng dung lượng $\le 512\text{ MB}$, tỷ lệ nén $\le 100\text{x}$ với entry $> 10\text{ MB}$), và miễn nhiễm tấn công mở rộng thực thể XML DTD (`Billion Laughs`) nhờ cấu hình phân tích của `pugixml`.

### Tầng 2 — Core Layout Engine (`CoreLogic`, 4 pha cô lập)
1. **Normalizer:** Chuẩn hóa và kiểm định hợp lệ section, kích thước trang, phông/cỡ chữ; ngắt sớm nếu gặp lỗi `Critical`.
2. **Measurer:** Shaping UTF-8 và đo glyph/line metrics qua **FreeType + HarfBuzz**, ngắt dòng từ dài không khoảng trắng, tính lề biên đệm hộp nổi, co ảnh theo tỉ lệ.
3. **Paginator:** Phân trang theo section (hỗ trợ xen kẽ Portrait / Landscape), thực thi `widow_orphan_control`, `keep_with_next`, `keep_lines`, `page_break_before`, lặp tiêu đề bảng `w:tblHeader`, kéo dài ô gộp dọc `w:vMerge`, ép tách an toàn hàng quá cao.
4. **Emitter:** Chọn Header/Footer (`default`, `first`, `even`), điền trường động (`PAGE`, `NUMPAGES`, `SECTIONPAGES`), quy đổi toàn bộ lệnh vẽ ra hệ tọa độ PDF Đề-các (đơn vị *points*).

### Tầng 3 — Writer (`DocumentWriters`)
* `WriterFacade` (được bọc tương thích qua `PdfWriter`) xác thực hợp đồng dữ liệu (`OutputContractValidator`), lập kế hoạch lớp vẽ nền $\rightarrow$ đường kẻ $\rightarrow$ ảnh $\rightarrow$ văn bản (`PageRenderPlanner`), nhúng TrueType & dựng PDF qua **PoDoFo**, sau đó ghi nguyên tử (`OutputFileSink`: ghi ra `.tmp` rồi đổi tên thay thế) để không tạo tệp PDF lỗi nửa chừng.

### Thư viện phụ thuộc & Bộ phông mã nguồn mở đi kèm

* **Thư viện C++ (`vcpkg.json`):** `freetype`, `harfbuzz`, `miniz`, `podofo`, `pugixml`.
* **Bộ phông mã nguồn mở đóng gói sẵn trong `assets/fonts/` (21 tệp, không đóng gói file cache):**
  * **Noto Sans** (`NotoSans-{Regular,Bold,Italic,BoldItalic}.ttf` — giấy phép [SIL OFL 1.1](assets/fonts/OFL.txt)): hỗ trợ đầy đủ tiếng Việt UTF-8 và fallback đa hệ chữ.
  * **Liberation Serif / Sans / Mono** (12 tệp `{Regular,Bold,Italic,BoldItalic}.ttf` — [LICENSE-Liberation.txt](assets/fonts/LICENSE-Liberation.txt)): thay thế đồng kích thước (metric-compatible) cho *Times New Roman*, *Arial* và *Courier New*.
  * **DejaVu Sans** (`DejaVuSans.ttf`, `DejaVuSans-Bold.ttf` — [LICENSE-DejaVu.txt](assets/fonts/LICENSE-DejaVu.txt)): tăng độ phủ ký hiệu toán học và Unicode mở rộng.

### Cấu trúc thư mục dự án

```text
tool_pdf/
├── .github/workflows/auto-release-main.yml  # CI build & đóng gói release Linux/Windows khi push main
├── CMakeLists.txt                           # Cấu hình biên dịch DocxToPdfConverter & 6 target CTest
├── CMakePresets.json                        # Preset Ninja (Linux) & VS2022 (Windows) với vcpkg
├── vcpkg.json                               # Khai báo 5 thư viện phụ thuộc C++
├── main.cpp                                 # Điểm vào CLI (--real / --demo) & cơ chế dọn dẹp RAII
├── assets/fonts/                            # Bộ phông NotoSans, Liberation, DejaVu & tệp giấy phép
├── include/
│   ├── core/d2p/                            # Hợp đồng dữ liệu (DocumentData.h) & header 4 pha Core
│   ├── readers/d2p/                         # Header bộ giải nén, bóc tách OpenXML & bảng mã ký hiệu
│   ├── writers/d2p/                         # Header kiểm định & kết xuất PDF
│   └── {core,readers,writers}/p2d/          # Khung thư mục chờ cho luồng PDF -> DOCX
├── src/
│   ├── core/d2p/                            # Triển khai Normalizer, Measurer, Paginator, Emitter & FontCatalogResolver
│   ├── readers/d2p/                         # Triển khai DocxReader, kiểm tra bảo mật ZIP & các parser OpenXML
│   ├── writers/d2p/                         # Triển khai PdfWriter, WriterFacade, ContentStreamComposer & OutputFileSink
│   └── {core,readers,writers}/p2d/          # Khung thư mục chờ cho luồng PDF -> DOCX
├── tests/                                   # Bộ 6 target kiểm thử (Writer, 4 pha Core, VisualHarness & fixtures)
└── test_data/                               # Bộ tài liệu DOCX mẫu & báo cáo kiểm thử trực quan
```

---

## 4. Phạm vi hỗ trợ & Giới hạn hiện tại (Beta 0.1)

### Đã hỗ trợ tốt
* Văn bản tiếng Việt UTF-8 đầy đủ dấu, kế thừa style (`docDefaults`, `basedOn`, theme fonts), thụt lề, tab stops, khoảng cách dòng/đoạn và căn lề (`Left`, `Center`, `Right`, `Justify`).
* Bảng nhiều trang hoàn chỉnh: lặp tiêu đề (`w:tblHeader`), gộp ngang (`w:gridSpan`), gộp dọc (`w:vMerge`) vắt qua ranh giới trang, `w:cantSplit`, viền/nền ô, và bảng lồng nhiều cấp.
* Tài liệu nhiều section xen kẽ trang đứng/ngang (`Portrait` $\leftrightarrow$ `Landscape`) với Header/Footer riêng theo `default` / `first` / `even` và đánh số trang động ở cả `<w:fldChar>` lẫn `<w:fldSimple>` (`PAGE`, `NUMPAGES`, `SECTIONPAGES`).
* Điều khiển ô kiểm Content Control `<w14:checkbox>` dựa trực tiếp vào trạng thái thực (`checked`, `checkedState`, `uncheckedState`).
* Ánh xạ ký hiệu kế thừa về Unicode chuẩn cho đủ 5 họ phông: **Symbol**, **Wingdings**, **Wingdings 2**, **Wingdings 3**, **Webdings** (trên `<w:t>`, `<w:sym>` và numbering bullet).
* Hình ảnh nội tuyến/thả nổi và hộp chữ thả nổi **Floating TextBox** (`<wp:anchor>` + `<w:txbxContent>`, biên đệm `<wps:bodyPr>`/`<a:bodyPr>`, căn lề `<wp:align>`, và `<v:textbox>` của VML).
* Chạy đồng thời nhiều tiến trình an toàn (cô lập thư mục tạm, ghi cache nguyên tử) và từ chối an toàn các tệp hỏng / tấn công Zip Slip / Zip Bomb.

### Giới hạn đã biết (Ngoài phạm vi Beta 0.1)
* **Công thức toán OMML (`<m:oMath>`):** Chưa dựng bố cục công thức toán học 2D (như phân số, căn thức); nội dung chữ trong công thức được trích xuất nối tiếp nhau dạng chuỗi thô.
* **Bố cục nhiều cột báo (`<w:cols>` với số cột $> 1$):** Hiện tại văn bản vẫn được dàn tuần tự theo 1 cột trên toàn chiều rộng vùng nội dung.
* **Track Changes (`<w:ins>` / `<w:del>`):** Nội dung chèn mới (`<w:ins>`) hiển thị như văn bản thường và nội dung đánh dấu xóa (`<w:del>`) được bỏ qua (chưa hiển thị chú giải/gạch ngang theo dấu vết sửa đổi).
* **Văn bản hai chiều RTL / BiDi (`<w:bidi/>`):** Chưa triển khai đầy đủ thuật toán sắp xếp Unicode BiDi và nối nét theo ngữ cảnh (contextual shaping) cho tiếng Ả Rập / Do Thái.
* **Footnotes / Endnotes & Hyperlink:** Chưa dựng vùng chú thích chân trang/cuối tài liệu; siêu liên kết hiển thị ở dạng văn bản tĩnh (chưa gắn PDF link annotation bấm được).
* **Ký tự ngoài tập glyph của phông gốc (CJK, Emoji bitmap 4-byte) hoặc ký tự điều khiển vô hình (`ZWSP`, `NBSP`, `SoftHyphen`):** Khi phông TrueType gốc của run không chứa glyph tương ứng, PoDoFo Writer có thể phát cảnh báo `InvalidFontData` và bỏ qua đoạn run chứa ký tự đó thay vì tự tách run sang phông thứ cấp.
