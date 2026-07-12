# PDF -> DOCX reverse pipeline plan

## Mục tiêu
Chuyển đổi ngược từ file PDF sang DOCX bằng C++ trong dự án hiện tại.

## Phạm vi phiên bản đầu tiên
- Hỗ trợ đọc text từ PDF
- Xuất ra DOCX tối thiểu gồm:
  - một đoạn văn cho mỗi dòng text
  - giữ xuống dòng cơ bản
- Không cố gắng tái tạo hoàn toàn bố cục ban đầu

## Kiến trúc đề xuất

### 1. Reader PDF
Thêm module mới:
- include/readers/PdfReader.h
- src/readers/pdf_reader.cpp

Nhiệm vụ:
- mở file PDF bằng PoDoFo
- duyệt từng page
- trích xuất text
- gom text thành các block theo thứ tự đọc

### 2. Chuyển đổi trung gian
Reuse cấu trúc dữ liệu hiện có:
- InputParagraph
- InputTextRun
- DocumentDataInput

Luồng:
- PDF text -> vector<string> lines
- mỗi line -> một InputParagraph
- mỗi paragraph -> một hoặc nhiều InputTextRun

### 3. Writer DOCX
Thêm module mới:
- include/writers/DocxWriter.h
- src/writers/docx_writer.cpp

Nhiệm vụ:
- tạo package DOCX cơ bản
- viết file word/document.xml
- tạo các file XML bắt buộc:
  - [Content_Types].xml
  - _rels/.rels
  - word/_rels/document.xml.rels
- nén thành file .docx bằng miniz hoặc thư viện nén khác

## Cấu trúc file DOCX tối thiểu
- [Content_Types].xml
- _rels/.rels
- word/document.xml
- word/_rels/document.xml.rels

## Bước triển khai thực tế
1. Đọc PDF bằng PoDoFo
2. Trích xuất text theo page
3. Chuyển text thành các paragraph
4. Tạo XML cho DOCX
5. Nén thành file .docx
6. Test với một file PDF đơn giản

## Gợi ý thư viện
- PoDoFo: đọc PDF
- pugixml: tạo XML
- miniz: tạo zip/docx

## Thách thức chính
- PDF không lưu text theo nghĩa “nguyên vẹn” như Word
- layout, bảng, ảnh, font có thể bị mất nhiều thông tin
- DOCX không thể tái tạo 100% PDF ban đầu nếu PDF là scan image

## Phương án triển khai tốt nhất
- Phiên bản 1: text-only, plain paragraphs
- Phiên bản 2: giữ line breaks và basic formatting
- Phiên bản 3: xử lý bảng/ảnh nếu cần

## Đề xuất ưu tiên
1. Xây dựng module đọc PDF text
2. Xuất DOCX tối thiểu
3. Sau đó mới làm phần layout và formatting
