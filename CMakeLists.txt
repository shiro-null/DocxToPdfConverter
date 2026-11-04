cmake_minimum_required(VERSION 3.15)
project(DocxToPdfConverter VERSION 1.0 LANGUAGES C CXX)

if (MSVC)
    add_compile_options(/MP /W4)
else()
    # Dành cho GCC trên Linux hoặc Clang trên macOS
    add_compile_options(-Wall -Wextra -O2)
endif()

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../vcpkg/scripts/buildsystems/vcpkg.cmake")
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "" FORCE)
endif()

if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows" CACHE STRING "" FORCE)
endif()

find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)
find_package(utf8proc CONFIG REQUIRED)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

set(WRITER_SOURCES
    src/writers/d2p/writer_diagnostics.cpp
    src/writers/d2p/core_coordinate_adapter.cpp
    src/writers/d2p/output_contract_validator.cpp
    src/writers/d2p/page_render_planner.cpp
    src/writers/d2p/font_resource_resolver.cpp
    src/writers/d2p/pdf_object_graph_builder.cpp
    src/writers/d2p/content_stream_composer.cpp
    src/writers/d2p/pdf_serializer.cpp
    src/writers/d2p/output_file_sink.cpp
    src/writers/d2p/writer_facade.cpp
    src/writers/d2p/pdf_writer.cpp
)

add_executable(DocxToPdfConverter
    main.cpp
    src/core/d2p/layout_engine.cpp
    src/core/d2p/page_manager.cpp
    src/core/d2p/text_layout_calculator.cpp
    src/core/d2p/text_tokenizer.cpp
    src/core/d2p/paragraph_line_breaker.cpp
    src/core/d2p/image_layout_calculator.cpp
    src/core/d2p/table_layout_calculator.cpp
    src/core/d2p/font_manager.cpp
    src/core/d2p/font_catalog_resolver.cpp
    src/core/d2p/diagnostic_log.cpp
    src/readers/d2p/docx_reader.cpp
    src/readers/d2p/docx_unzip.cpp
    src/readers/d2p/reader_diagnostics.cpp
    ${WRITER_SOURCES}
    src/readers/d2p/docx_internal.cpp
    src/readers/d2p/docx_numbering.cpp
    src/readers/d2p/docx_paragraphs.cpp
    src/readers/d2p/docx_sections.cpp
    src/readers/d2p/docx_settings.cpp
    src/readers/d2p/docx_styles.cpp
    src/readers/d2p/docx_tables.cpp
)

target_compile_definitions(DocxToPdfConverter PRIVATE UTF8PROC_STATIC)
target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo miniz::miniz pugixml utf8proc::utf8proc)

add_custom_command(TARGET DocxToPdfConverter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
        $<TARGET_FILE_DIR:DocxToPdfConverter>/assets/fonts
)

if(BUILD_TESTING)
    add_executable(WriterTests
        tests/writer_tests.cpp
        src/core/d2p/diagnostic_log.cpp
        ${WRITER_SOURCES}
    )
    target_link_libraries(WriterTests PRIVATE podofo::podofo)
    add_custom_command(TARGET WriterTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
            $<TARGET_FILE_DIR:WriterTests>/assets/fonts
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures
            $<TARGET_FILE_DIR:WriterTests>/fixtures
    )
    add_test(NAME WriterTests COMMAND WriterTests)
    set_tests_properties(WriterTests PROPERTIES WORKING_DIRECTORY $<TARGET_FILE_DIR:WriterTests>)

    add_executable(ReaderTests
        tests/reader_tests.cpp
        src/core/d2p/diagnostic_log.cpp
        src/readers/d2p/docx_reader.cpp
        src/readers/d2p/docx_settings.cpp
        src/readers/d2p/docx_unzip.cpp
        src/readers/d2p/reader_diagnostics.cpp
        src/readers/d2p/docx_internal.cpp
        src/readers/d2p/docx_numbering.cpp
        src/readers/d2p/docx_paragraphs.cpp
        src/readers/d2p/docx_sections.cpp
        src/readers/d2p/docx_styles.cpp
        src/readers/d2p/docx_tables.cpp
    )
    target_compile_definitions(ReaderTests PRIVATE UTF8PROC_STATIC)
    target_link_libraries(ReaderTests PRIVATE miniz::miniz pugixml utf8proc::utf8proc)
    add_test(NAME ReaderTests COMMAND ReaderTests)
    set_tests_properties(ReaderTests PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

message(STATUS "BIEN DICH TOAN BO DU AN D2P THANH KHOI THONG NHAT")