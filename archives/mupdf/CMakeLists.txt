find_package(PkgConfig REQUIRED)
pkg_check_modules(MUPDF IMPORTED_TARGET mupdf)

add_library(archive_pdf MODULE mupdf_plugin.c)

set_target_properties(archive_pdf PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set_target_properties(archive_pdf PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
    )
endforeach()

target_link_libraries(archive_pdf PRIVATE image_plugin_api SDL3::SDL3)

if(TARGET PkgConfig::MUPDF)
    target_link_libraries(archive_pdf PRIVATE PkgConfig::MUPDF)
else()
    # Respaldo directo si el paquete de MSYS2 no incluye archivo .pc
    find_path(MUPDF_INCLUDE_DIR mupdf/fitz.h REQUIRED)
    find_library(MUPDF_LIBRARY NAMES mupdf libmupdf REQUIRED)
    find_library(MUPDF_THIRD_LIBRARY NAMES mupdf-third libmupdf-third)

    target_include_directories(archive_pdf PRIVATE ${MUPDF_INCLUDE_DIR})
    target_link_libraries(archive_pdf PRIVATE ${MUPDF_LIBRARY})
    if(MUPDF_THIRD_LIBRARY)
        target_link_libraries(archive_pdf PRIVATE ${MUPDF_THIRD_LIBRARY})
    endif()
endif()
