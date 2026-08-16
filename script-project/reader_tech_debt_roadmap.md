LỘ TRÌNH DỌN DẸP NỢ KỸ THUẬT - MODULE DOCX READER (PHASE 1)
Người phụ trách: Khang
Mục tiêu: Tối ưu hóa mã nguồn, tuân thủ nguyên tắc thiết kế dự án và dọn dẹp các đoạn mã rác trước khi tích hợp với CoreLogic.

🔴 ƯU TIÊN SỐ 1: BẮT BUỘC SỬA NGAY (BLOCKER)
1. Vi phạm luật thép của dự án: Viết tắt vô tội vạ
Vấn đề: Trong các tệp mã nguồn, tên biến và tham số đang bị viết tắt rất bừa bãi (vd: rPr, pPr, tcPr, trPr, ilvl, sz_val, num_id).

Hành động: Bắt buộc phải tái cấu trúc (Refactor) và đổi tên biến sang dạng tường minh 100%.

rPr -> run_properties

pPr -> paragraph_properties

tcPr -> table_cell_properties

ilvl -> integer_level

sz_val -> size_value

num_id -> numbering_identifier

Lưu ý: Đây là quy tắc bất di bất dịch của dự án, cấm viết tắt bằng mọi giá.

2. Vi phạm nguyên tắc DRY (Don't Repeat Yourself)
Vấn đề: Luồng logic quét và xử lý đoạn văn (<w:p>) cũng như bảng biểu (<w:tbl>) đang bị copy-paste thủ công ở 3 nơi khác nhau:

Hàm quét toàn bộ tài liệu chính.

Hàm appendBlocksFromContentNode (quét đầu/chân trang).

Hàm parseCellContent (quét nội dung lồng trong ô bảng).

Hành động: Gộp chung logic lặp lại này thành một hàm tiện ích duy nhất (ví dụ: parseNodeIntoBlocks). Mọi nơi cần xử lý XML Node chỉ việc gọi hàm này để tái sử dụng mã nguồn.

3. Tệp tiêu đề docx_internal.h bị biến thành "God Header" (Thùng rác)
Vấn đề: Toàn bộ các khai báo hàm từ extractParagraphProperties cho tới read_text_file_from_path đang bị nhồi nhét hết vào tệp docx_internal.h, dù chúng đã được chia về các tệp header con (như docx_styles.h, docx_tables.h).

Hành động: Xóa các khai báo hàm thừa thãi trong docx_internal.h. Chỉ giữ lại các cấu trúc dữ liệu nền tảng (ThemeFonts, NumberingDefinition, StylesDefinition). Các tệp mã nguồn .cpp cần xài hàm nào thì tự đi #include đúng cái header chứa hàm đó.

4. Thiết kế Hướng đối tượng (OOP) nửa mùa
Vấn đề: Lớp DocxReader kế thừa giao diện IDocumentReader nhưng hàm Parse lại chỉ dùng để bọc một cái hàm tự do (free function) tên là parseWordDocument.

Hành động: Xóa bỏ hoàn toàn hàm tự do parseWordDocument. Chuyển toàn bộ logic cốt lõi của việc đọc tài liệu vào thẳng bên trong phương thức DocxReader::Parse.

🟡 ƯU TIÊN SỐ 2: CẢNH BÁO LỖI TIỀM ẨN
1. Gắn cứng (Hardcode) đường dẫn thư mục word/
Vấn đề: Cấu trúc WordprocessingContext đang tự động giả định thư mục chứa dữ liệu luôn tên là word (word_directory = package_root_directory / "word";). Điều này sai với chuẩn OPC của Microsoft (người dùng có thể đổi tên thư mục này thành tên khác).

Hành động: Viết thêm logic đọc tệp _rels/.rels gốc ở ngoài cùng để tự động dò tìm đường dẫn thật của thư mục chứa nội dung cốt lõi, không được gán cứng chuỗi "word".

🔵 HẠN CHẾ ĐÃ BIẾT (KNOWN LIMITATIONS - DÀNH CHO PHASE 2)
Ghi chú: Các tính năng này tạm thời phong ấn, không cần làm trong Phase 1 để tập trung tối ưu hiệu năng.

Chú thích (Footnotes / Endnotes): Hiện tại hệ thống đang chủ động bỏ qua.

Đường dẫn siêu liên kết (Hyperlinks): Đang lấy được chữ hiển thị nhưng chưa móc được địa chỉ trang web (URL) bên dưới.

Hộp văn bản nổi (Text Boxes): Đang bị bỏ qua hoàn toàn.

Công thức toán học gốc (m:oMath): Chưa có cơ chế đọc cấu trúc toán học mặc định của MS Word.

Đánh số trang tự động (Dynamic Fields): Đầu trang và chân trang chưa nhận diện được các biến số tăng tự động.