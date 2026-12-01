find_package(JPEG REQUIRED)

add_library(decoder_jpg MODULE jpg_decoder.c)

set_target_properties(decoder_jpg PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set_target_properties(decoder_jpg PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
    )
endforeach()

target_link_libraries(decoder_jpg
    PRIVATE image_plugin_api
    PRIVATE JPEG::JPEG
)
