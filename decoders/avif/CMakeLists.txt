find_package(libavif CONFIG REQUIRED)

add_library(decoder_avif MODULE avif_decoder.c)
set_target_properties(decoder_avif PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

target_link_libraries(decoder_avif PRIVATE image_plugin_api avif)
