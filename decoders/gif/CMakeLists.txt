find_package(GIF REQUIRED)

add_library(decoder_gif MODULE gif_decoder.c)
set_target_properties(decoder_gif PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

target_link_libraries(decoder_gif PRIVATE image_plugin_api GIF::GIF)
