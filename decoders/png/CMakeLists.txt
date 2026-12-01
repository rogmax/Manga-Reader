find_package(PNG REQUIRED)

find_package(PNG REQUIRED)

add_library(decoder_png MODULE png_decoder.c)

set_target_properties(decoder_png PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set_target_properties(decoder_png PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
    )
endforeach()

target_link_libraries(decoder_png
    PRIVATE image_plugin_api
    PRIVATE PNG::PNG
)
