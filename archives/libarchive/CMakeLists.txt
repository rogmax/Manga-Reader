find_package(LibArchive REQUIRED)

add_library(archive_libarchive MODULE libarchive_plugin.c)

set_target_properties(archive_libarchive PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}")
endforeach()

target_link_libraries(archive_libarchive
    PRIVATE image_plugin_api
    PRIVATE LibArchive::LibArchive
)
