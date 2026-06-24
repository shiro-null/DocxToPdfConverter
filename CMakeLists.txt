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
    src/readers/docx_unzip.cpp
    src/writers/docx_writers.cpp
    include/readers/DocxReader.h
    include/readers/IDocumentReader.h
    include/writers/IDocumentWriter.h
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



