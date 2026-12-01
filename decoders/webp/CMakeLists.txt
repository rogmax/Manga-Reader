find_package(PkgConfig REQUIRED)
pkg_check_modules(WEBP REQUIRED libwebp libwebpdemux)

add_library(decoder_webp MODULE webp_decoder.c)

set_target_properties(decoder_webp PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set_target_properties(decoder_webp PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
    )
endforeach()

target_include_directories(decoder_webp PRIVATE ${WEBP_INCLUDE_DIRS})
target_link_directories(decoder_webp PRIVATE ${WEBP_LIBRARY_DIRS})
target_link_libraries(decoder_webp
    PRIVATE image_plugin_api
    PRIVATE ${WEBP_LIBRARIES}
)
