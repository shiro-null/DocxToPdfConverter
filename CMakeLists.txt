cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Khai báo các thư viện cốt lõi luôn luôn phải có
find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)

# Nạp đường dẫn chứa các tệp tiêu đề
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# =========================================================
# TẠO CÔNG TẮC CHUYỂN ĐỔI CHẾ ĐỘ BIÊN DỊCH
# =========================================================
# Công tắc này mặc định là OFF (Nghĩa là biên dịch toàn bộ dự án)
option(ENABLE_CORE_ISOLATION_MODE "Kich hoat che do chi bien dich phan loi de thu nghiem" ON)

if(ENABLE_CORE_ISOLATION_MODE)
    # TRƯỜNG HỢP BẬT CÔNG TẮC: Nạp đầy đủ 5 tệp tin thực thi của phần lõi
    add_executable(DocxToPdfConverter 
        main.cpp
        src/core/layout_engine.cpp
        src/core/page_manager.cpp 
        src/core/text_layout_calculator.cpp
        src/core/image_layout_calculator.cpp
        src/core/table_layout_calculator.cpp
        include/core/ImageLayoutCalculator.h
        include/core/TableLayoutCalculator.h
    )
    
    # Kích hoạt từ khóa trong main.cpp để ẩn đi mã nguồn của phần đọc và phần ghi
    target_compile_definitions(DocxToPdfConverter PRIVATE ISOLATE_CORE_MODULE)
    target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo)
    
    message(STATUS "DANG BAT CHE DO CO LAP CORE (ISOLATION MODE) - Chi dung de test Demo")

else()
    # TRƯỜNG HỢP TẮT CÔNG TẮC: Nạp đầy đủ các thư viện và tệp tin bên ngoài
    find_package(miniz CONFIG REQUIRED)
    find_package(pugixml CONFIG REQUIRED)

    add_executable(DocxToPdfConverter 
        main.cpp
        src/core/layout_engine.cpp
        src/core/page_manager.cpp 
        src/core/text_layout_calculator.cpp
        src/core/image_layout_calculator.cpp
        src/core/table_layout_calculator.cpp
        src/readers/docx_reader.cpp
        src/readers/docx_unzip.cpp
        src/writers/docx_writers.cpp
    )
    target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo miniz::miniz pugixml)
    
    message(STATUS "DANG TAT CHE DO CO LAP - Bien dich toan bo du an")
endif()