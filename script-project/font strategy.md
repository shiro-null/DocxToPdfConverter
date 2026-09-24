Tầng 1 (Ưu tiên số 1 - Phông xịn): Quét hệ điều hành tìm đúng file phông gốc (Windows Registry trên Win, hoặc thư mục /usr/share/fonts, /Library/Fonts trên Linux/Mac). Có phông xịn thì dùng ngay.

Tầng 2 (Bảng Index Map trong code): Nếu máy Linux/Mac thiếu phông Windows, bảng map trong FontManager sẽ trỏ sang phông thay thế tương đương độ đo (Liberation, Carlito, Caladea, DejaVu Sans).

Tầng 3 (Chốt chặn an toàn cuối cùng - Bundled Assets): Trong thư mục assets/fonts/ của dự án đã có sẵn bộ phông Noto Sans chuẩn mã nguồn mở. Nếu cả hệ điều hành không có phông nào dùng được, FontManager sẽ trỏ về phông nội bộ này để đo đạc và vẽ chữ, đảm bảo hệ thống không bao giờ bị đứng hình hay sập luồng tính toán toạ độ.