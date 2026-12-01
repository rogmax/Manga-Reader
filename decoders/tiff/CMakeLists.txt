find_package(TIFF REQUIRED)

add_library(decoder_tiff MODULE tiff_decoder.c)
set_target_properties(decoder_tiff PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

target_link_libraries(decoder_tiff PRIVATE image_plugin_api TIFF::TIFF)
