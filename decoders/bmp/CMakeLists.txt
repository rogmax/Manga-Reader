add_library(decoder_bmp MODULE bmp_decoder.c)
set_target_properties(decoder_bmp PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

target_link_libraries(decoder_bmp PRIVATE image_plugin_api SDL3::SDL3)
