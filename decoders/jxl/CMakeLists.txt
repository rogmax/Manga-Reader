find_package(PkgConfig REQUIRED)
pkg_check_modules(JXL REQUIRED IMPORTED_TARGET libjxl libjxl_threads)

add_library(decoder_jxl MODULE jxl_decoder.cpp)
set_target_properties(decoder_jxl PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

target_link_libraries(decoder_jxl PRIVATE image_plugin_api PkgConfig::JXL)
