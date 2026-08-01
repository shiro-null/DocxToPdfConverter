cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../vcpkg/scripts/buildsystems/vcpkg.cmake")
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "" FORCE)
endif()

if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows" CACHE STRING "" FORCE)
endif()

find_package(freetype CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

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

target_link_libraries(DocxToPdfConverter PRIVATE freetype podofo::podofo miniz::miniz pugixml)

message(STATUS "BIEN DICH TOAN BO DU AN D2P THANH KHOI THONG NHAT")