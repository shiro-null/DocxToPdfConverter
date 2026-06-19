# Cấu hình dự án cơ bản và phiên bản C++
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
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# =========================================================
# 2. CẤU HÌNH TARGET CHO CÔNG CỤ CHÍNH (DocxToPdfConverter)
# =========================================================
# Khai báo tệp thực thi chính với main.cpp và các tệp thành phần cốt lõi
add_executable(DocxToPdfConverter 
    main.cpp
    src/core/layout_engine.cpp
    src/readers/docx_reader.cpp
    include/readers/IDocumentReader.h
    include/writers/PdfWriter.h
    include/core/DocumentData.h
    include/core/LayoutEngine.h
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
# 3. CẤU HÌNH TARGET CHO CÔNG CỤ PHỤ TRỢ XML (XmlTreeDumper)
# =========================================================
# Khai báo tệp thực thi phụ trợ để nghiên cứu cấu trúc cây XML
add_executable(XmlTreeDumper src/readers/xml_tree_dumper.cpp)

# Liên kết thư viện giải nén và phân tích XML cho công cụ phụ trợ
target_link_libraries(XmlTreeDumper PRIVATE
    miniz::miniz
    pugixml
)

# =========================================================
# 4. CẤU HÌNH TARGET CHO CÔNG CỤ TRÍCH XUẤT VĂN BẢN (TextExtractor)
# =========================================================
# Khai báo tệp thực thi thử nghiệm để lấy văn bản thô giữ nguyên bố cục
add_executable(TextExtractor src/readers/text_extractor.cpp)

# Liên kết thư viện giải nén và phân tích XML cho công cụ trích xuất
target_link_libraries(TextExtractor PRIVATE
    miniz::miniz
    pugixml
)

# =========================================================
# 5. CẤU HÌNH TARGET CHO CÔNG CỤ GIẢI NÉN DOCX (DocxUnzipper)
# =========================================================
# Khai báo tệp thực thi để giải nén các file .docx ra thư mục test/unzip
add_executable(DocxUnzipper src/readers/docx_unzip.cpp)

# Liên kết thư viện giải nén (miniz) cho công cụ
# Lưu ý: std::filesystem đã được tích hợp sẵn trong C++17 trên MSVC nên không cần link riêng
target_link_libraries(DocxUnzipper PRIVATE
    miniz::miniz
)