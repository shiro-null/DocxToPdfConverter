# Cấu hình dự án cơ bản 
cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# 1. TÌM KIẾM THƯ VIỆN ĐÃ CÀI ĐẶT
# ---------------------------------------------------------
find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

# Cấu hình thư mục chứa các tệp tiêu đề (headers) cho toàn dự án
# Dựa theo cấu trúc thư mục hiện tại có sẵn thư mục "include" [cite: 30]
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# =========================================================
# 2. CẤU HÌNH TARGET CHO CÔNG CỤ CHÍNH (DocxToPdfConverter)
# =========================================================
# Khai báo tệp thực thi chính với main.cpp và các header 
# Việc đưa các tệp .h vào add_executable giúp IDE (như VS Code) hiển thị cấu trúc tốt hơn [cite: 1, 3, 4]
add_executable(DocxToPdfConverter 
    main.cpp
    include/readers/IDocumentReader.h
    include/writers/PdfWriter.h
    # Gợi ý: Nếu có các tệp .cpp tương ứng, hãy thêm chúng vào đây.
)

# Chỉ liên kết những thư viện mà công cụ chính thực sự sử dụng 
target_link_libraries(DocxToPdfConverter PRIVATE
    freetype
    harfbuzz::harfbuzz
    podofo::podofo
    miniz::miniz
    pugixml
)

# =========================================================
# 3. CẤU HÌNH TARGET CHO CÔNG CỤ PHỤ TRỢ (XmlTreeDumper / Demo)
# =========================================================
# Khai báo tệp thực thi phụ trợ để nghiên cứu cấu trúc XML
# Yêu cầu: Bạn cần tạo một tệp mã nguồn mới tên là xml_tree_dumper.cpp chứa hàm main() riêng biệt
add_executable(XmlTreeDumper src/readers/xml_tree_dumper.cpp)

# Công cụ phụ trợ chỉ cần giải nén (miniz) và phân tích XML (pugixml)
# Không cần liên kết với freetype, harfbuzz hay podofo để tối ưu hóa thời gian biên dịch
target_link_libraries(XmlTreeDumper PRIVATE
    miniz::miniz
    pugixml
)

# =========================================================
# TARGET CHO CÔNG CỤ TRÍCH XUẤT VĂN BẢN (GIỮ BỐ CỤC)
# =========================================================
add_executable(TextExtractor src/readers/text_extractor.cpp) # Nhớ đổi thành src/text_extractor.cpp nếu mày nhét nó vô thư mục src
target_link_libraries(TextExtractor PRIVATE
    miniz::miniz
    pugixml
)