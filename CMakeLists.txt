cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Khai báo các thư viện cốt lõi luôn luôn phải có
find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)

# Nạp đường dẫn chứa các tệp tiêu đề (bao gồm cả các thư mục con d2p)
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/core/d2p
    ${CMAKE_CURRENT_SOURCE_DIR}/include/readers/d2p
    ${CMAKE_CURRENT_SOURCE_DIR}/include/writers/d2p
)

# =========================================================
# TẠO CÔNG TẮC CHUYỂN ĐỔI CHẾ ĐỘ BIÊN DỊCH
# =========================================================
option(ENABLE_CORE_ISOLATION_MODE "Kich hoat che do chi bien dich phan loi de thu nghiem" ON)

if(ENABLE_CORE_ISOLATION_MODE)
    # TRƯỜNG HỢP BẬT CÔNG TẮC: Nạp đầy đủ các tệp tin của phần lõi d2p
    add_executable(DocxToPdfConverter 
        main.cpp
        src/core/d2p/layout_engine.cpp
        src/core/d2p/page_manager.cpp 
        src/core/d2p/text_layout_calculator.cpp
        src/core/d2p/image_layout_calculator.cpp
        src/core/d2p/table_layout_calculator.cpp
        src/core/d2p/font_manager.cpp
        include/core/d2p/ImageLayoutCalculator.h
        include/core/d2p/TableLayoutCalculator.h
        include/core/d2p/FontManager.h
    )
    
    # Kích hoạt từ khóa trong main.cpp để ẩn đi mã nguồn của phần đọc và phần ghi
    target_compile_definitions(DocxToPdfConverter PRIVATE ISOLATE_CORE_MODULE)
    target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo)
    
    message(STATUS "DANG BAT CHE DO CO LAP CORE D2P (ISOLATION MODE) - Chi dung de test Demo")

else()
    # TRƯỜNG HỢP TẮT CÔNG TẮC: Nạp đầy đủ các thư viện và tệp tin bên ngoài
    find_package(miniz CONFIG REQUIRED)
    find_package(pugixml CONFIG REQUIRED)

    add_executable(DocxToPdfConverter 
        main.cpp
        src/core/d2p/layout_engine.cpp
        src/core/d2p/page_manager.cpp 
        src/core/d2p/text_layout_calculator.cpp
        src/core/d2p/image_layout_calculator.cpp
        src/core/d2p/table_layout_calculator.cpp
        src/core/d2p/font_manager.cpp
        src/readers/d2p/docx_reader.cpp
        src/readers/d2p/docx_unzip.cpp
        src/writers/d2p/docx_writers.cpp
    )
    target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo miniz::miniz pugixml)
    
    message(STATUS "DANG TAT CHE DO CO LAP - Bien dich toan bo du an D2P")
endif()