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

if(WIN32 AND NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows" CACHE STRING "" FORCE)
endif()

find_package(freetype CONFIG REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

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
    src/readers/d2p/docx_reader.cpp
    src/readers/d2p/docx_unzip.cpp
    src/readers/d2p/reader_diagnostics.cpp
    src/readers/d2p/docx_settings.cpp
    ${WRITER_SOURCES}
    src/readers/d2p/docx_internal.cpp
    src/readers/d2p/docx_numbering.cpp
    src/readers/d2p/docx_paragraphs.cpp
    include/readers/d2p/docx_math.h
    src/readers/d2p/docx_math.cpp
    src/readers/d2p/docx_sections.cpp
    src/readers/d2p/docx_styles.cpp
    src/readers/d2p/docx_tables.cpp
    include/core/d2p/FontCatalogResolver.h
    src/core/d2p/font_catalog_resolver.cpp
    include/core/d2p/LayoutLogger.h
    src/core/d2p/LayoutLogger.cpp
    include/core/d2p/NormalizedDocument.h
    include/core/d2p/INormalizationPass.h
    include/core/d2p/DocumentNormalizer.h
    src/core/d2p/document_normalizer.cpp
    src/core/d2p/normalization_passes.cpp
    include/core/d2p/IFontMetricsProvider.h
    include/core/d2p/FreeTypeHarfBuzzMetricsProvider.h
    src/core/d2p/freetype_harfbuzz_metrics_provider.cpp
    include/core/d2p/MeasuredDocument.h
    include/core/d2p/LayoutMeasurer.h
    src/core/d2p/layout_measurer.cpp
    src/core/d2p/paragraph_layout_measurer.cpp
    include/core/d2p/MathLayoutEngine.h
    src/core/d2p/math_layout_engine.cpp
    src/core/d2p/table_layout_measurer.cpp
    src/core/d2p/image_layout_measurer.cpp
    include/core/d2p/PaginatedDocument.h
    include/core/d2p/LayoutPaginator.h
    src/core/d2p/layout_paginator.cpp
    include/core/d2p/LayoutEmitter.h
    src/core/d2p/layout_emitter.cpp
    include/readers/d2p/LegacySymbolEncodingTable.h
    src/readers/d2p/legacy_symbol_encoding_table.cpp
)

target_link_libraries(DocxToPdfConverter PRIVATE freetype harfbuzz::harfbuzz podofo::podofo miniz::miniz pugixml)

add_custom_command(TARGET DocxToPdfConverter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
        $<TARGET_FILE_DIR:DocxToPdfConverter>/assets/fonts
)

if(BUILD_TESTING)
    add_executable(WriterTests
        tests/writer_tests.cpp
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

    add_executable(CoreNormalizerTests
        tests/core_normalizer_tests.cpp
        src/core/d2p/LayoutLogger.cpp
        src/core/d2p/document_normalizer.cpp
        src/core/d2p/normalization_passes.cpp
    )
    add_test(NAME CoreNormalizerTests COMMAND CoreNormalizerTests)

    add_executable(CoreMeasurerTests
        tests/core_measurer_tests.cpp
        src/core/d2p/LayoutLogger.cpp
        src/core/d2p/document_normalizer.cpp
        src/core/d2p/normalization_passes.cpp
        src/core/d2p/font_catalog_resolver.cpp
        src/core/d2p/freetype_harfbuzz_metrics_provider.cpp
        src/core/d2p/layout_measurer.cpp
        src/core/d2p/paragraph_layout_measurer.cpp
        src/core/d2p/math_layout_engine.cpp
        src/core/d2p/table_layout_measurer.cpp
        src/core/d2p/image_layout_measurer.cpp
    )
    target_link_libraries(CoreMeasurerTests PRIVATE freetype harfbuzz::harfbuzz)
    add_custom_command(TARGET CoreMeasurerTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
            $<TARGET_FILE_DIR:CoreMeasurerTests>/assets/fonts
    )
    add_test(NAME CoreMeasurerTests COMMAND CoreMeasurerTests)
    set_tests_properties(CoreMeasurerTests PROPERTIES WORKING_DIRECTORY $<TARGET_FILE_DIR:CoreMeasurerTests>)

    add_executable(CorePaginatorTests
        tests/core_paginator_tests.cpp
        src/core/d2p/LayoutLogger.cpp
        src/core/d2p/layout_paginator.cpp
    )
    add_test(NAME CorePaginatorTests COMMAND CorePaginatorTests)

    add_executable(CoreEmitterTests
        tests/core_emitter_tests.cpp
        src/core/d2p/LayoutLogger.cpp
        src/core/d2p/document_normalizer.cpp
        src/core/d2p/normalization_passes.cpp
        src/core/d2p/font_catalog_resolver.cpp
        src/core/d2p/freetype_harfbuzz_metrics_provider.cpp
        src/core/d2p/layout_measurer.cpp
        src/core/d2p/paragraph_layout_measurer.cpp
        src/core/d2p/math_layout_engine.cpp
        src/core/d2p/table_layout_measurer.cpp
        src/core/d2p/image_layout_measurer.cpp
        src/core/d2p/layout_paginator.cpp
        src/core/d2p/layout_emitter.cpp
        src/core/d2p/layout_engine.cpp
    )
    target_link_libraries(CoreEmitterTests PRIVATE freetype harfbuzz::harfbuzz)
    add_test(NAME CoreEmitterTests COMMAND CoreEmitterTests)

    add_executable(CoreVisualHarness
        tests/visual_harness/visual_harness_main.cpp
        tests/visual_harness/visual_harness_scenarios.cpp
        tests/visual_harness/geometry_invariant_checker.cpp
        tests/visual_harness/svg_visual_report_writer.cpp
        src/core/d2p/LayoutLogger.cpp
        src/core/d2p/document_normalizer.cpp
        src/core/d2p/normalization_passes.cpp
        src/core/d2p/font_catalog_resolver.cpp
        src/core/d2p/freetype_harfbuzz_metrics_provider.cpp
        src/core/d2p/layout_measurer.cpp
        src/core/d2p/paragraph_layout_measurer.cpp
        src/core/d2p/math_layout_engine.cpp
        src/core/d2p/table_layout_measurer.cpp
        src/core/d2p/image_layout_measurer.cpp
        src/core/d2p/layout_paginator.cpp
        src/core/d2p/layout_emitter.cpp
        src/core/d2p/layout_engine.cpp
    )
    target_link_libraries(CoreVisualHarness PRIVATE freetype harfbuzz::harfbuzz)
    add_custom_command(TARGET CoreVisualHarness POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
            $<TARGET_FILE_DIR:CoreVisualHarness>/assets/fonts
    )
    add_test(NAME CoreVisualHarness COMMAND CoreVisualHarness)
    set_tests_properties(CoreVisualHarness PROPERTIES WORKING_DIRECTORY $<TARGET_FILE_DIR:CoreVisualHarness>)
endif()

message(STATUS "BIEN DICH TOAN BO DU AN D2P THANH KHOI THONG NHAT")