cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Khai báo các thư viện cốt lõi luôn luôn phải có
find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

# Nạp đường dẫn chứa các tệp tiêu đề (Chỉ giữ lại thư mục gốc để ép buộc khai báo tường minh trong code)
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# Nạp đầy đủ các thư viện và tệp tin bên ngoài thành một khối thống nhất
add_executable(DocxToPdfConverter 
    main.cpp
    src/core/d2p/layout_engine.cpp
    src/core/d2p/page_manager.cpp 
    src/core/d2p/text_layout_calculator.cpp
    src/core/d2p/image_layout_calculator.cpp
    src/core/d2p/table_layout_calculator.cpp
    src/core/d2p/font_manager.cpp
    src/readers/d2p/docx_reader.cpp
    # The following were turned into headers and are now included via docx_reader.cpp
    # src/readers/d2p/docx_styles.cpp
    # src/readers/d2p/docx_numbering.cpp
    # src/readers/d2p/docx_paragraphs.cpp
    # src/readers/d2p/docx_tables.cpp
    # src/readers/d2p/docx_sections.cpp
    src/readers/d2p/docx_unzip.cpp
    src/writers/d2p/docx_writers.cpp
)

# The header-only files are still part of the project for IDE visibility,
# but they are not compiled separately.

target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo miniz::miniz pugixml)

message(STATUS "BIEN DICH TOAN BO DU AN D2P THANH KHOI THONG NHAT")