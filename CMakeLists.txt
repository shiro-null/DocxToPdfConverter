cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Kéo một lúc 5 thằng vô luôn
find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

# File chạy chỉ còn đúng 1 mình main.cpp
add_executable(DocxToPdfConverter main.cpp
    include/readers/IDocumentReader.h
    include/writers/PdfWriter.h)

# Nối dây mạng nhện
target_link_libraries(DocxToPdfConverter PRIVATE
    freetype
    harfbuzz::harfbuzz
    podofo::podofo
    miniz::miniz
    pugixml
)